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

#include "tracker_hub_protocol.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <thread>

namespace wivrn
{

// Consumer client for the Tracker Hub daemon. The reader thread reconnects
// automatically and delivers decoded messages to a listener.
class tracker_hub_client
{
public:
	struct listener
	{
		virtual ~listener() = default;

		virtual void tracker_hub_connected() {}
		virtual void tracker_hub_disconnected() {}
		virtual void tracker_hub_tracker_list(const nlohmann::json &) {}
		virtual void tracker_hub_tracker_state(const nlohmann::json &) {}
		virtual void tracker_hub_tracker_pose(const tracker_hub::tracker_pose &) {}
		virtual void tracker_hub_calibration_status(const nlohmann::json &) {}
	};

	tracker_hub_client(std::string socket_path, uint16_t slots, listener & listener);
	~tracker_hub_client();

	tracker_hub_client(const tracker_hub_client &) = delete;
	tracker_hub_client & operator=(const tracker_hub_client &) = delete;

	void start();
	void stop();

	bool connected() const
	{
		return connected_.load();
	}

	bool send_reference_frame(const tracker_hub::reference_frame & value);
	bool send_set_enabled(const std::string & id, bool enabled);
	bool send_set_power(const std::string & id, const std::string & power);
	bool send_set_role(const std::string & id, const std::string & role);

private:
	enum class read_result
	{
		frame,
		timeout,
		disconnected,
	};

	enum class io_result
	{
		ok,
		timeout,
		disconnected,
	};

	void run(std::stop_token stop);
	bool connect_socket();
	void disconnect_socket();
	bool send_hello();
	bool send_frame(tracker_hub::message_type type, std::span<const uint8_t> payload);
	bool send_json(tracker_hub::message_type type, const nlohmann::json & value);
	read_result read_frame(tracker_hub::frame & out, int timeout_ms);
	io_result recv_exact(void * data, size_t size, int timeout_ms);
	void handle_frame(const tracker_hub::frame & value);

	std::string socket_path;
	uint16_t slots;
	listener & listener_;

	std::jthread thread;
	std::mutex send_mutex;
	std::atomic<int> fd{-1};
	std::atomic<bool> connected_{false};
	uint64_t sequence = 0; // guarded by send_mutex
};

} // namespace wivrn
