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

#include "tracker_hub_client.h"
#include "wivrn_external_tracker.h"
#include "wivrn_ipc.h"

#include "xrt/xrt_device.h"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace wivrn
{

// Owns the Tracker Hub client and its fixed pool of generic tracker slots.
class tracker_hub_source : public tracker_hub_client::listener
{
public:
	tracker_hub_source(std::string socket_path,
	                   int slot_count,
	                   int reference_rate,
	                   xrt_tracking_origin * origin,
	                   std::function<void()> state_changed);
	~tracker_hub_source() = default;

	const std::vector<wivrn_external_tracker *> & slots() const
	{
		return slot_ptrs;
	}

	void start();
	void stop();

	std::vector<from_monado::tracker_info> list() const;

	void set_enabled(const std::string & id, bool enabled);
	void set_power(const std::string & id, const std::string & power);
	void set_role(const std::string & id, const std::string & role);

	void send_reference_frame(XrTime time_ns,
	                          const xrt_space_relation & hmd,
	                          const xrt_space_relation & left,
	                          const xrt_space_relation & right);

	std::chrono::steady_clock::time_point next_reference_deadline() const
	{
		return next_reference;
	}

private:
	void tracker_hub_connected() override;
	void tracker_hub_disconnected() override;
	void tracker_hub_tracker_list(const nlohmann::json & value) override;
	void tracker_hub_tracker_state(const nlohmann::json & value) override;
	void tracker_hub_tracker_pose(const tracker_hub::tracker_pose & value) override;
	void tracker_hub_calibration_status(const nlohmann::json & value) override;

	void mark_all_disconnected();
	void notify_state_changed();

	std::vector<std::unique_ptr<wivrn_external_tracker>> slot_storage;
	std::vector<wivrn_external_tracker *> slot_ptrs;
	std::function<void()> state_changed;
	tracker_hub_client client;
	std::chrono::nanoseconds reference_period;
	std::chrono::steady_clock::time_point next_reference;
};

} // namespace wivrn
