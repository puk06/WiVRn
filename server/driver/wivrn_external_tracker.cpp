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

#include "wivrn_external_tracker.h"

#include "driver/clock_offset.h"
#include "utils/method.h"

#include "util/u_device_id.h"
#include "util/u_logging.h"
#include "xrt/xrt_defines.h"
#include "xrt/xrt_results.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <iterator>

namespace wivrn
{

namespace
{
template <size_t N>
bool is_finite(const std::array<float, N> & values)
{
	return std::ranges::all_of(values, [](float value) { return std::isfinite(value); });
}

xrt_space_relation_flags to_monado_flags(uint32_t flags)
{
	uint32_t out = 0;

	if (flags & tracker_hub::orientation_valid)
		out |= XRT_SPACE_RELATION_ORIENTATION_VALID_BIT;
	if (flags & tracker_hub::position_valid)
		out |= XRT_SPACE_RELATION_POSITION_VALID_BIT;
	if (flags & tracker_hub::orientation_tracked)
		out |= XRT_SPACE_RELATION_ORIENTATION_TRACKED_BIT;
	if (flags & tracker_hub::position_tracked)
		out |= XRT_SPACE_RELATION_POSITION_TRACKED_BIT;
	if (flags & tracker_hub::linear_velocity_valid)
		out |= XRT_SPACE_RELATION_LINEAR_VELOCITY_VALID_BIT;
	if (flags & tracker_hub::angular_velocity_valid)
		out |= XRT_SPACE_RELATION_ANGULAR_VELOCITY_VALID_BIT;

	return static_cast<xrt_space_relation_flags>(out);
}

std::string sanitize_serial(const std::string & value)
{
	std::string out;
	out.reserve(value.size());

	for (char c: value)
	{
		const auto uc = static_cast<unsigned char>(c);
		if (std::isalnum(uc) or c == '.' or c == '_' or c == '-')
			out.push_back(c);
		else
			out.push_back('-');
	}

	return out;
}

} // namespace

wivrn_external_tracker::wivrn_external_tracker(uint32_t slot, xrt_tracking_origin * origin) :
        xrt_device{
                .id = u_device_id_generate(),
                .name = XRT_DEVICE_VIVE_TRACKER,
                .device_type = XRT_DEVICE_TYPE_GENERIC_TRACKER,
                .hmd = nullptr,
                .tracking_origin = origin,
                .supported = {
                        .orientation_tracking = true,
                        .position_tracking = true,
                },
                .update_inputs = method_pointer<&wivrn_external_tracker::update_inputs>,
                .get_tracked_pose = method_pointer<&wivrn_external_tracker::get_tracked_pose>,
                .destroy = [](xrt_device *) {},
        },
        slot(slot)
{
	pose_input.name = XRT_INPUT_GENERIC_TRACKER_POSE;
	pose_input.active = true;

	inputs = &pose_input;
	input_count = 1;

	std::lock_guard lock(metadata_mutex);
	rebuild_metadata_locked();
}

void wivrn_external_tracker::rebuild_metadata_locked()
{
	auto name = display_name.empty()
	                    ? std::format("Tracker Hub Slot {}", slot)
	                    : std::format("Tracker Hub: {}", display_name);

	if (not role_name.empty() and role_name != "none")
		name += std::format(" ({})", role_name);

	strlcpy(str, name.c_str(), std::size(str));

	const auto key = tracker_id.empty() ? std::format("slot-{}", slot) : tracker_id;
	const auto serial_value = "th-" + sanitize_serial(key);
	strlcpy(serial, serial_value.c_str(), std::size(serial));
}

xrt_result_t wivrn_external_tracker::update_inputs()
{
	return XRT_SUCCESS;
}

xrt_result_t wivrn_external_tracker::get_tracked_pose(xrt_input_name name, int64_t at_timestamp_ns, xrt_space_relation * out_relation)
{
	if (name != XRT_INPUT_GENERIC_TRACKER_POSE)
	{
		U_LOG_XDEV_UNSUPPORTED_INPUT(this, u_log_get_global_level(), name);
		return XRT_ERROR_INPUT_UNSUPPORTED;
	}

	if (not enabled.load() or not connected.load())
	{
		*out_relation = XRT_SPACE_RELATION_ZERO;
		return XRT_ERROR_INPUT_UNSUPPORTED;
	}

	auto [production_timestamp, relation] = poses.get_at(at_timestamp_ns);
	(void)production_timestamp;

	if (relation.relation_flags == XRT_SPACE_RELATION_BITMASK_NONE)
	{
		*out_relation = XRT_SPACE_RELATION_ZERO;
		return XRT_ERROR_INPUT_UNSUPPORTED;
	}

	*out_relation = relation;
	return XRT_SUCCESS;
}

void wivrn_external_tracker::update(const tracker_hub::tracker_pose & value, XrTime timestamp)
{
	if (not connected.load() or not enabled.load())
		return;

	if (not is_finite(value.p.position) or not is_finite(value.p.orientation) or
	    not is_finite(value.linear_velocity) or not is_finite(value.angular_velocity))
		return;

	float norm_squared = 0;
	for (float component: value.p.orientation)
		norm_squared += component * component;

	if (not std::isfinite(norm_squared) or norm_squared < 0.1f)
		return;

	const xrt_space_relation relation{
	        .relation_flags = to_monado_flags(value.p.relation_flags),
	        .pose = {
	                .orientation = {
	                        .x = value.p.orientation[0],
	                        .y = value.p.orientation[1],
	                        .z = value.p.orientation[2],
	                        .w = value.p.orientation[3],
	                },
	                .position = {
	                        .x = value.p.position[0],
	                        .y = value.p.position[1],
	                        .z = value.p.position[2],
	                },
	        },
	        .linear_velocity = {
	                .x = value.linear_velocity[0],
	                .y = value.linear_velocity[1],
	                .z = value.linear_velocity[2],
	        },
	        .angular_velocity = {
	                .x = value.angular_velocity[0],
	                .y = value.angular_velocity[1],
	                .z = value.angular_velocity[2],
	        },
	};

	poses.update_tracking(timestamp, timestamp, relation, clock_offset{.b = 0, .stable = true});
}

void wivrn_external_tracker::set_hub_info(const nlohmann::json & value)
{
	std::lock_guard lock(metadata_mutex);

	const auto new_id = value.value("id", std::string{});
	if (new_id != tracker_id)
		poses.reset();

	tracker_id = new_id;
	display_name = value.value("name", std::string{});
	role_name = value.value("role", std::string{"none"});
	source_id = value.value("source", std::string{});
	battery = value.contains("battery") and not value["battery"].is_null()
	                  ? value["battery"].get<int>()
	                  : -1;

	connected = value.value("connected", false);
	enabled = value.value("enabled", false);

	rebuild_metadata_locked();
}

void wivrn_external_tracker::set_state(const nlohmann::json & value)
{
	std::lock_guard lock(metadata_mutex);

	if (value.contains("connected") and not value["connected"].is_null())
		connected = value["connected"].get<bool>();
	if (value.contains("enabled") and not value["enabled"].is_null())
		enabled = value["enabled"].get<bool>();
	if (value.contains("battery") and not value["battery"].is_null())
		battery = value["battery"].get<int>();
	if (value.contains("role") and not value["role"].is_null())
		role_name = value["role"].get<std::string>();

	rebuild_metadata_locked();
}

void wivrn_external_tracker::clear_hub_info()
{
	std::lock_guard lock(metadata_mutex);

	if (not tracker_id.empty())
		poses.reset();

	tracker_id.clear();
	display_name.clear();
	role_name = "none";
	source_id.clear();
	battery = -1;
	connected = false;
	enabled = false;

	rebuild_metadata_locked();
}

void wivrn_external_tracker::set_connected(bool value)
{
	if (connected.exchange(value) == value)
		return;

	if (not value)
		poses.reset();
}

std::string wivrn_external_tracker::id() const
{
	std::lock_guard lock(metadata_mutex);
	return tracker_id;
}

std::string wivrn_external_tracker::name() const
{
	std::lock_guard lock(metadata_mutex);
	return str;
}

std::string wivrn_external_tracker::serial_string() const
{
	std::lock_guard lock(metadata_mutex);
	return serial;
}

std::string wivrn_external_tracker::role() const
{
	std::lock_guard lock(metadata_mutex);
	return role_name;
}

std::string wivrn_external_tracker::source_name() const
{
	std::lock_guard lock(metadata_mutex);
	return source_id;
}

int wivrn_external_tracker::battery_level() const
{
	std::lock_guard lock(metadata_mutex);
	return battery;
}

std::string wivrn_external_tracker::dashboard_id() const
{
	std::lock_guard lock(metadata_mutex);
	if (not tracker_id.empty())
		return "hub:" + tracker_id;
	return std::format("hub:slot-{}", slot);
}

} // namespace wivrn
