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

#include "wivrn_vut_tracker.h"

#include "driver/clock_offset.h"
#include "math/m_api.h"
#include "os/os_time.h"
#include "utils/method.h"
#include "utils/overloaded.h"

#include "util/u_device_id.h"
#include "util/u_logging.h"
#include "xrt/xrt_defines.h"
#include "xrt/xrt_results.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <type_traits>

namespace wivrn
{

namespace
{
constexpr uint32_t flag_rotation_only = 1u << 5;
constexpr uint8_t state_ready = 8;

// VIVE Ultimate Tracker SDK uses X forward, Y left, Z up.
// OpenXR uses X right, Y up, -Z forward.
const xrt_quat & basis_rotation()
{
	static const xrt_quat rotation = [] {
		// Columns are the SDK axes expressed in OpenXR coordinates.
		xrt_matrix_3x3 matrix{{
		        0,
		        -1,
		        0,
		        0,
		        0,
		        1,
		        -1,
		        0,
		        0,
		}};
		xrt_quat result;
		math_quat_from_matrix_3x3(&matrix, &result);
		return result;
	}();
	return rotation;
}

const xrt_quat & basis_rotation_inverse()
{
	static const xrt_quat rotation = [] {
		const xrt_quat & q = basis_rotation();
		return xrt_quat{-q.x, -q.y, -q.z, q.w};
	}();
	return rotation;
}

template <size_t N>
bool is_finite(const std::array<float, N> & values)
{
	return std::ranges::all_of(values, [](float value) { return std::isfinite(value); });
}

int64_t realtime_to_monotonic_offset()
{
	timespec realtime{};
	timespec monotonic{};
	clock_gettime(CLOCK_REALTIME, &realtime);
	clock_gettime(CLOCK_MONOTONIC, &monotonic);
	return (int64_t(monotonic.tv_sec) - int64_t(realtime.tv_sec)) * 1'000'000'000 +
	       (int64_t(monotonic.tv_nsec) - int64_t(realtime.tv_nsec));
}
} // namespace

wivrn_vut_tracker::wivrn_vut_tracker(uint32_t index, xrt_tracking_origin * origin) :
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
                .update_inputs = method_pointer<&wivrn_vut_tracker::update_inputs>,
                .get_tracked_pose = method_pointer<&wivrn_vut_tracker::get_tracked_pose>,
                .destroy = [](xrt_device *) {},
        },
        index(index)
{
	auto unique_name = std::format("VIVE Ultimate Tracker {}", index);
	strlcpy(str, unique_name.c_str(), std::size(str));

	auto unique_serial = std::format("vut-{}", index);
	strlcpy(serial, unique_serial.c_str(), std::size(serial));

	pose_input.name = XRT_INPUT_GENERIC_TRACKER_POSE;
	pose_input.active = true;

	inputs = &pose_input;
	input_count = 1;
}

xrt_result_t wivrn_vut_tracker::update_inputs()
{
	return XRT_SUCCESS;
}

xrt_result_t wivrn_vut_tracker::get_tracked_pose(xrt_input_name name, int64_t at_timestamp_ns, xrt_space_relation * out_relation)
{
	if (name != XRT_INPUT_GENERIC_TRACKER_POSE)
	{
		U_LOG_XDEV_UNSUPPORTED_INPUT(this, u_log_get_global_level(), name);
		return XRT_ERROR_INPUT_UNSUPPORTED;
	}

	if (not user_enabled.load() or not connected.load())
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

void wivrn_vut_tracker::update(const vut::update_event & update, XrTime timestamp)
{
	if (not is_finite(update.location) or not is_finite(update.rotation) or
	    not is_finite(update.velocity) or not is_finite(update.angular_velocity))
		return;

	xrt_quat sdk_orientation{
	        .x = update.rotation[0],
	        .y = update.rotation[1],
	        .z = update.rotation[2],
	        .w = update.rotation[3],
	};

	float norm_squared = math_quat_dot(&sdk_orientation, &sdk_orientation);
	if (not std::isfinite(norm_squared) or norm_squared < 0.1f)
		return;
	math_quat_normalize(&sdk_orientation);

	xrt_quat rotated;
	xrt_quat orientation;
	math_quat_rotate(&basis_rotation(), &sdk_orientation, &rotated);
	math_quat_rotate(&rotated, &basis_rotation_inverse(), &orientation);

	uint32_t flag_bits = XRT_SPACE_RELATION_ORIENTATION_VALID_BIT;

	const bool rotation_only = update.flags & flag_rotation_only;
	if (not rotation_only)
	{
		flag_bits |= XRT_SPACE_RELATION_POSITION_VALID_BIT;
		flag_bits |= XRT_SPACE_RELATION_LINEAR_VELOCITY_VALID_BIT;
		flag_bits |= XRT_SPACE_RELATION_ANGULAR_VELOCITY_VALID_BIT;
	}

	if (update.state == state_ready)
	{
		flag_bits |= XRT_SPACE_RELATION_ORIENTATION_TRACKED_BIT;
		if (not rotation_only)
			flag_bits |= XRT_SPACE_RELATION_POSITION_TRACKED_BIT;
	}

	xrt_space_relation relation{
	        .relation_flags = xrt_space_relation_flags(flag_bits),
	        .pose = {
	                .orientation = orientation,
	                .position = {
	                        .x = -update.location[1],
	                        .y = update.location[2],
	                        .z = -update.location[0],
	                },
	        },
	};

	if (not rotation_only)
	{
		relation.linear_velocity = {
		        .x = -update.velocity[1],
		        .y = update.velocity[2],
		        .z = -update.velocity[0],
		};
		relation.angular_velocity = {
		        .x = -update.angular_velocity[1],
		        .y = update.angular_velocity[2],
		        .z = -update.angular_velocity[0],
		};
	}

	if (not connected.load())
		U_LOG_I("VIVE Ultimate Tracker %u: first pose received (state %u)", index, update.state);

	poses.update_tracking(timestamp, timestamp, relation, clock_offset{.b = 0, .stable = true});
	last_update_ns = timestamp;
	connected = true;
}

void wivrn_vut_tracker::set_connected(bool value)
{
	if (connected.exchange(value) == value)
		return;

	if (not value)
	{
		last_update_ns = 0;
		poses.reset();
	}
}

void wivrn_vut_tracker::set_enabled(bool value)
{
	user_enabled = value;
}

bool wivrn_vut_tracker::is_connected() const
{
	return connected.load();
}

bool wivrn_vut_tracker::is_enabled() const
{
	return user_enabled.load();
}

bool wivrn_vut_tracker::stale(XrTime now, XrTime timeout) const
{
	if (not connected.load())
		return false;

	XrTime last = last_update_ns;
	return last != 0 and now - last > timeout;
}

wivrn_vut_source::wivrn_vut_source(std::string socket_path, std::vector<wivrn_vut_tracker *> trackers, std::function<void()> state_changed) :
        socket_path(std::move(socket_path)),
        trackers(std::move(trackers)),
        state_changed(std::move(state_changed)),
        realtime_to_monotonic_ns(realtime_to_monotonic_offset())
{
	thread = std::jthread([this](std::stop_token stop) { run(stop); });
}

wivrn_vut_source::~wivrn_vut_source()
{
	thread.request_stop();
}

void wivrn_vut_source::notify_state_changed()
{
	if (state_changed)
		state_changed();
}

XrTime wivrn_vut_source::timestamp(int64_t timestamp_us, XrTime now) const
{
	// The SDK reports Unix epoch microseconds. Reject values that would
	// overflow or that clearly come from a different clock domain.
	constexpr int64_t max_timestamp_us = 9'000'000'000'000'000;
	if (timestamp_us < 0 or timestamp_us > max_timestamp_us)
		return now;

	XrTime result = timestamp_us * 1'000 + realtime_to_monotonic_ns;
	if (result < now - 10'000'000'000 or result > now + 1'000'000'000)
		return now;
	return result;
}

void wivrn_vut_source::run(std::stop_token stop)
{
	constexpr XrTime stale_timeout = 1'000'000'000;
	constexpr XrTime sweep_interval = 500'000'000;
	constexpr XrTime clock_interval = 10'000'000'000;

	vut::ipc_client client(socket_path);
	bool unavailable_logged = false;

	auto disable_all = [this] {
		bool changed = false;
		for (auto * tracker: trackers)
		{
			changed |= tracker->is_connected();
			tracker->set_connected(false);
		}
		if (changed)
			notify_state_changed();
	};

	XrTime last_sweep = os_monotonic_get_ns();
	XrTime last_clock_update = last_sweep;

	auto periodic = [&](XrTime now) {
		if (now - last_clock_update >= clock_interval)
		{
			// Re-read the wall clock offset so a system clock adjustment does
			// not leave the tracker timestamps in the wrong domain.
			realtime_to_monotonic_ns = realtime_to_monotonic_offset();
			last_clock_update = now;
		}

		if (now - last_sweep < sweep_interval)
			return;
		last_sweep = now;

		bool changed = false;
		for (auto * tracker: trackers)
		{
			if (not tracker->stale(now, stale_timeout))
				continue;
			U_LOG_W("VIVE Ultimate Tracker %u: pose timeout", tracker->id());
			tracker->set_connected(false);
			changed = true;
		}
		if (changed)
			notify_state_changed();
	};

	while (not stop.stop_requested())
	{
		if (not client.connect())
		{
			if (not unavailable_logged)
			{
				U_LOG_W("VIVE Ultimate Tracker: cannot connect to %s, waiting for a tracker server", socket_path.c_str());
				unavailable_logged = true;
			}

			for (int i = 0; i < 10 and not stop.stop_requested(); ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			periodic(os_monotonic_get_ns());
			continue;
		}

		U_LOG_I("VIVE Ultimate Tracker: connected to %s", socket_path.c_str());
		unavailable_logged = false;
		last_sweep = os_monotonic_get_ns();
		last_clock_update = last_sweep;

		while (not stop.stop_requested())
		{
			vut::event event;
			auto result = client.read(event, 100);

			periodic(os_monotonic_get_ns());

			if (result == vut::ipc_client::read_result::timeout)
				continue;

			if (result == vut::ipc_client::read_result::disconnected)
			{
				U_LOG_W("VIVE Ultimate Tracker: disconnected from %s", socket_path.c_str());
				disable_all();
				client.disconnect();
				break;
			}

			std::visit(utils::overloaded{
			                   [&](const vut::add_event & add) {
				                   U_LOG_I("VIVE Ultimate Tracker %u connected: %s", add.id, add.name.c_str());
				                   if (add.id < trackers.size())
				                   {
					                   bool was_connected = trackers[add.id]->is_connected();
					                   trackers[add.id]->set_connected(true);
					                   if (not was_connected)
						                   notify_state_changed();
				                   }
			                   },
			                   [&](const vut::update_event & update) {
				                   if (update.id >= trackers.size())
					                   return;
				                   bool was_connected = trackers[update.id]->is_connected();
				                   trackers[update.id]->update(update, timestamp(update.timestamp_us, os_monotonic_get_ns()));
				                   if (not was_connected)
					                   notify_state_changed();
			                   },
			                   [&](const vut::remove_event & remove) {
				                   if (remove.id >= trackers.size())
					                   return;
				                   U_LOG_I("VIVE Ultimate Tracker %u disconnected", remove.id);
				                   bool was_connected = trackers[remove.id]->is_connected();
				                   trackers[remove.id]->set_connected(false);
				                   if (was_connected)
					                   notify_state_changed();
			                   },
			                   [&](const vut::server_start_event &) {
				                   U_LOG_I("VIVE Ultimate Tracker: server started");
			                   },
			                   [&](const vut::server_stop_event &) {
				                   U_LOG_I("VIVE Ultimate Tracker: server stopped");
				                   disable_all();
			                   },
			           },
			           event);
		}
	}
}

} // namespace wivrn
