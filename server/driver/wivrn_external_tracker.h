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
#include "tracker_hub_protocol.h"

#include "xrt/xrt_device.h"

#include <atomic>
#include <mutex>
#include <nlohmann/json.hpp>
#include <string>

namespace wivrn
{

// One fixed Tracker Hub slot, exposed as a generic OpenXR tracker.
class wivrn_external_tracker : public xrt_device
{
	tracker_pose_list poses;
	xrt_input pose_input;
	uint32_t slot;

	std::atomic_bool connected = false;
	std::atomic_bool enabled = false;

	mutable std::mutex metadata_mutex;
	std::string tracker_id;
	std::string display_name;
	std::string role_name = "none";
	std::string source_id;
	int battery = -1;

	void rebuild_metadata_locked();

public:
	using base_t = xrt_device;

	wivrn_external_tracker(uint32_t slot, xrt_tracking_origin * origin);

	xrt_result_t update_inputs();
	xrt_result_t get_tracked_pose(xrt_input_name name, int64_t at_timestamp_ns, xrt_space_relation * out_relation);

	void update(const tracker_hub::tracker_pose & value, XrTime timestamp);
	void set_hub_info(const nlohmann::json & value);
	void set_state(const nlohmann::json & value);
	void clear_hub_info();
	void set_connected(bool value);

	bool is_connected() const
	{
		return connected.load();
	}

	bool is_enabled() const
	{
		return enabled.load();
	}

	std::string id() const;
	std::string name() const;
	std::string serial_string() const;
	std::string role() const;
	std::string source_name() const;
	int battery_level() const;
	std::string dashboard_id() const;
};

} // namespace wivrn
