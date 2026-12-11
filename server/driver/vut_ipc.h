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

#include <array>
#include <cstdint>
#include <string>
#include <variant>

namespace wivrn::vut
{

// Number of tracker slots supported by the VIVE Ultimate Tracker SDK.
constexpr uint32_t max_trackers = 5;

constexpr size_t header_size = 16;
constexpr size_t update_payload_size = 64;

enum class message : uint8_t
{
	stop = 0,
	start = 1,
	add = 2,
	update = 3,
	click = 4,
	remove = 5,
	status = 6,
};

struct add_event
{
	uint32_t id;
	std::string name;
};

struct update_event
{
	uint32_t id;
	std::array<float, 3> location;
	std::array<float, 4> rotation; // qx, qy, qz, qw
	std::array<float, 3> velocity;
	std::array<float, 3> angular_velocity;
	int64_t timestamp_us;
	uint32_t flags;
	uint8_t state;
	uint8_t battery;
};

struct remove_event
{
	uint32_t id;
};

struct server_start_event
{};

struct server_stop_event
{};

using event = std::variant<add_event, update_event, remove_event, server_start_event, server_stop_event>;

// Client for the tracker server IPC protocol, as implemented by
// tracker_ipc_client_ref.py in the VIVE Ultimate Tracker SDK.
class ipc_client
{
	int fd = -1;
	std::string path;

public:
	enum class read_result
	{
		event,
		timeout,
		disconnected,
	};

	explicit ipc_client(std::string path);
	~ipc_client();

	ipc_client(const ipc_client &) = delete;
	ipc_client & operator=(const ipc_client &) = delete;

	bool connect();
	void disconnect();

	read_result read(event & out, int timeout_ms);

private:
	bool recv_exact(void * data, size_t size, int timeout_ms);
};

} // namespace wivrn::vut
