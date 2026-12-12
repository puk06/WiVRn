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

#pragma once

#include "driver/wivrn_generic_tracker.h"
#include "vut_ipc.h"

#include "xrt/xrt_device.h"
#include "xrt/xrt_tracking.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace wivrn
{

class wivrn_vut_tracker : public xrt_device
{
	tracker_pose_list poses;
	xrt_input pose_input;
	uint32_t index;
	std::atomic_bool connected = false;
	std::atomic_bool user_enabled = true;
	std::atomic<XrTime> last_update_ns = 0;

public:
	using base_t = xrt_device;
	wivrn_vut_tracker(uint32_t index, xrt_tracking_origin * origin);

	xrt_result_t update_inputs();
	xrt_result_t get_tracked_pose(xrt_input_name name, int64_t at_timestamp_ns, xrt_space_relation * out_relation);

	void update(const vut::update_event & update, XrTime timestamp);
	void set_connected(bool connected);
	void set_enabled(bool enabled);
	bool is_connected() const;
	bool is_enabled() const;
	bool stale(XrTime now, XrTime timeout) const;
	uint32_t id() const
	{
		return index;
	}
};

// Reads poses from a VIVE Ultimate Tracker SDK tracker server and feeds the
// tracker devices. The HTC SDK itself is never linked into WiVRn.
class wivrn_vut_source
{
	std::string socket_path;
	std::vector<wivrn_vut_tracker *> trackers;
	std::function<void()> state_changed;
	int64_t realtime_to_monotonic_ns;
	std::jthread thread;

	void notify_state_changed();

public:
	wivrn_vut_source(std::string socket_path, std::vector<wivrn_vut_tracker *> trackers, std::function<void()> state_changed);
	~wivrn_vut_source();

	wivrn_vut_source(const wivrn_vut_source &) = delete;
	wivrn_vut_source & operator=(const wivrn_vut_source &) = delete;

private:
	void run(std::stop_token stop);
	XrTime timestamp(int64_t timestamp_us, XrTime now) const;
};

} // namespace wivrn
