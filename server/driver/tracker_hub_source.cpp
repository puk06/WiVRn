/*
 * WiVRn VR streaming
 * Copyright (C) 2026  WiVRn contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "tracker_hub_source.h"

#include "util/u_logging.h"

#include <algorithm>

namespace wivrn
{

namespace
{
uint32_t to_protocol_flags(xrt_space_relation_flags flags)
{
	uint32_t out = 0;

	if (flags & XRT_SPACE_RELATION_ORIENTATION_VALID_BIT)
		out |= tracker_hub::orientation_valid;
	if (flags & XRT_SPACE_RELATION_POSITION_VALID_BIT)
		out |= tracker_hub::position_valid;
	if (flags & XRT_SPACE_RELATION_ORIENTATION_TRACKED_BIT)
		out |= tracker_hub::orientation_tracked;
	if (flags & XRT_SPACE_RELATION_POSITION_TRACKED_BIT)
		out |= tracker_hub::position_tracked;
	if (flags & XRT_SPACE_RELATION_LINEAR_VELOCITY_VALID_BIT)
		out |= tracker_hub::linear_velocity_valid;
	if (flags & XRT_SPACE_RELATION_ANGULAR_VELOCITY_VALID_BIT)
		out |= tracker_hub::angular_velocity_valid;

	return out;
}

tracker_hub::pose to_protocol_pose(const xrt_space_relation & relation)
{
	return {
	        .position = {
	                relation.pose.position.x,
	                relation.pose.position.y,
	                relation.pose.position.z,
	        },
	        .orientation = {
	                relation.pose.orientation.x,
	                relation.pose.orientation.y,
	                relation.pose.orientation.z,
	                relation.pose.orientation.w,
	        },
	        .relation_flags = to_protocol_flags(relation.relation_flags),
	};
}
} // namespace

tracker_hub_source::tracker_hub_source(std::string socket_path,
                                       int slot_count,
                                       int reference_rate,
                                       xrt_tracking_origin * origin,
                                       std::function<void()> state_changed) :
        state_changed(std::move(state_changed)),
        client(std::move(socket_path), static_cast<uint16_t>(slot_count), *this),
        reference_period(std::chrono::nanoseconds(std::chrono::seconds(1)) / std::max(1, reference_rate)),
        next_reference(std::chrono::steady_clock::now())
{
	slot_storage.reserve(slot_count);
	slot_ptrs.reserve(slot_count);

	for (int i = 0; i < slot_count; ++i)
	{
		auto & slot = slot_storage.emplace_back(std::make_unique<wivrn_external_tracker>(i, origin));
		slot_ptrs.push_back(slot.get());
	}
}

void tracker_hub_source::start()
{
	client.start();
}

void tracker_hub_source::stop()
{
	client.stop();
}

std::vector<from_monado::tracker_info> tracker_hub_source::list() const
{
	std::vector<from_monado::tracker_info> out;
	out.reserve(slot_ptrs.size());

	for (auto * slot: slot_ptrs)
	{
		out.push_back({
		        .id = slot->dashboard_id(),
		        .name = slot->name(),
		        .serial = slot->serial_string(),
		        .source = slot->source_name(),
		        .role = slot->role(),
		        .group = "",
		        .connected = slot->is_connected(),
		        .enabled = slot->is_enabled(),
		        .controllable = true,
		        .battery = slot->battery_level(),
		});
	}

	return out;
}

void tracker_hub_source::set_enabled(const std::string & id, bool enabled)
{
	if (id.empty())
		return;
	client.send_set_enabled(id, enabled);
}

void tracker_hub_source::set_power(const std::string & id, const std::string & power)
{
	if (id.empty())
		return;
	client.send_set_power(id, power);
}

void tracker_hub_source::set_role(const std::string & id, const std::string & role)
{
	if (id.empty())
		return;
	client.send_set_role(id, role);
}

void tracker_hub_source::send_reference_frame(XrTime time_ns,
                                              const xrt_space_relation & hmd,
                                              const xrt_space_relation & left,
                                              const xrt_space_relation & right)
{
	tracker_hub::reference_frame frame{};
	frame.time_ns = time_ns;
	frame.reference_space = tracker_hub::reference_space_hmd_origin;
	frame.hmd = to_protocol_pose(hmd);
	frame.left = to_protocol_pose(left);
	frame.right = to_protocol_pose(right);

	if (hmd.relation_flags != XRT_SPACE_RELATION_BITMASK_NONE)
		frame.flags |= tracker_hub::reference_flag_hmd;
	if (left.relation_flags != XRT_SPACE_RELATION_BITMASK_NONE)
		frame.flags |= tracker_hub::reference_flag_left;
	if (right.relation_flags != XRT_SPACE_RELATION_BITMASK_NONE)
		frame.flags |= tracker_hub::reference_flag_right;

	client.send_reference_frame(frame);
	next_reference = std::chrono::steady_clock::now() + reference_period;
}

void tracker_hub_source::tracker_hub_connected()
{
	U_LOG_I("Tracker Hub: connected");
	mark_all_disconnected();
	notify_state_changed();
}

void tracker_hub_source::tracker_hub_disconnected()
{
	U_LOG_W("Tracker Hub: disconnected");
	mark_all_disconnected();
	notify_state_changed();
}

void tracker_hub_source::tracker_hub_tracker_list(const nlohmann::json & value)
{
	std::vector<bool> seen(slot_storage.size(), false);

	auto trackers = value.find("trackers");
	if (trackers != value.end() and trackers->is_array())
	{
		for (const auto & tracker: *trackers)
		{
			const int index = tracker.value("index", -1);
			if (index < 0 or index >= static_cast<int>(slot_storage.size()))
				continue;

			slot_storage[index]->set_hub_info(tracker);
			seen[index] = true;
		}
	}

	for (size_t i = 0; i < slot_storage.size(); ++i)
	{
		if (not seen[i])
			slot_storage[i]->clear_hub_info();
	}

	notify_state_changed();
}

void tracker_hub_source::tracker_hub_tracker_state(const nlohmann::json & value)
{
	const int index = value.value("index", -1);
	if (index < 0 or index >= static_cast<int>(slot_storage.size()))
		return;

	slot_storage[index]->set_state(value);
	notify_state_changed();
}

void tracker_hub_source::tracker_hub_tracker_pose(const tracker_hub::tracker_pose & value)
{
	if (value.tracker_index < slot_storage.size())
		slot_storage[value.tracker_index]->update(value, value.time_ns);
}

void tracker_hub_source::tracker_hub_calibration_status(const nlohmann::json & value)
{
	U_LOG_I("Tracker Hub calibration %s: %s (%.0f%%, %.2f cm, %.1f deg) %s",
	        value.value("group", "").c_str(),
	        value.value("state", "").c_str(),
	        value.value("progress", 0.0f) * 100.0f,
	        value.value("deviation_m", 0.0f) * 100.0f,
	        value.value("deviation_deg", 0.0f),
	        value.value("message", "").c_str());
}

void tracker_hub_source::mark_all_disconnected()
{
	for (auto * slot: slot_ptrs)
		slot->set_connected(false);
}

void tracker_hub_source::notify_state_changed()
{
	if (state_changed)
		state_changed();
}

} // namespace wivrn
