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

#include "vut_ipc.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace wivrn::vut
{

ipc_client::ipc_client(std::string path) : path(std::move(path))
{
}

ipc_client::~ipc_client()
{
	disconnect();
}

bool ipc_client::connect()
{
	if (fd >= 0)
		return true;

	if (path.size() >= sizeof(sockaddr_un::sun_path))
		return false;

	int new_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (new_fd < 0)
		return false;

	sockaddr_un addr{};
	addr.sun_family = AF_UNIX;
	std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);

	if (::connect(new_fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
	{
		::close(new_fd);
		return false;
	}

	fd = new_fd;
	return true;
}

void ipc_client::disconnect()
{
	if (fd >= 0)
	{
		::close(fd);
		fd = -1;
	}
}

bool ipc_client::recv_exact(void * data, size_t size, int timeout_ms)
{
	auto * out = static_cast<uint8_t *>(data);
	size_t done = 0;

	auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

	while (done < size)
	{
		auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
		if (remaining <= 0)
			return false;

		pollfd pfd{
		        .fd = fd,
		        .events = POLLIN,
		        .revents = 0,
		};

		int ret;
		do
		{
			ret = poll(&pfd, 1, int(remaining));
		} while (ret < 0 && errno == EINTR);

		if (ret <= 0)
			return false;

		if (pfd.revents & (POLLERR | POLLNVAL))
			return false;

		ssize_t received = recv(fd, out + done, size - done, 0);
		if (received == 0)
			return false;
		if (received < 0)
		{
			if (errno == EINTR)
				continue;
			if (errno == EAGAIN || errno == EWOULDBLOCK)
				continue;
			return false;
		}

		done += received;
	}

	return true;
}

ipc_client::read_result ipc_client::read(event & out, int timeout_ms)
{
	if (fd < 0)
		return read_result::disconnected;

	pollfd pfd{
	        .fd = fd,
	        .events = POLLIN,
	        .revents = 0,
	};

	int ret;
	do
	{
		ret = poll(&pfd, 1, timeout_ms);
	} while (ret < 0 && errno == EINTR);

	if (ret == 0)
		return read_result::timeout;
	if (ret < 0)
		return read_result::disconnected;
	if (pfd.revents & (POLLERR | POLLNVAL))
		return read_result::disconnected;
	if (not(pfd.revents & (POLLIN | POLLHUP)))
		return read_result::timeout;
	if ((pfd.revents & POLLHUP) and not(pfd.revents & POLLIN))
		return read_result::disconnected;

	std::array<uint8_t, header_size> header{};
	if (not recv_exact(header.data(), header.size(), 500))
		return read_result::disconnected;

	uint32_t id;
	std::memcpy(&id, header.data(), sizeof(id));
	uint8_t msg = header[4];
	uint8_t payload_size = header[5];
	std::array<uint8_t, 10> params{};
	std::memcpy(params.data(), header.data() + 6, params.size());

	std::array<uint8_t, 255> payload{};
	if (payload_size > 0 and not recv_exact(payload.data(), payload_size, 500))
		return read_result::disconnected;

	switch (message(msg))
	{
		case message::start:
			out = server_start_event{};
			return read_result::event;

		case message::stop:
			out = server_stop_event{};
			return read_result::event;

		case message::add: {
			std::string name(reinterpret_cast<const char *>(payload.data()), payload_size);
			if (auto null = name.find('\0'); null != std::string::npos)
				name.resize(null);
			out = add_event{
			        .id = id,
			        .name = std::move(name),
			};
			return read_result::event;
		}

		case message::update: {
			if (payload_size < update_payload_size)
				return read_result::timeout;

			update_event update{
			        .id = id,
			        .state = params[0],
			        .battery = params[3],
			};

			const uint8_t * p = payload.data();
			std::memcpy(update.location.data(), p + 0, sizeof(update.location));
			std::memcpy(update.rotation.data(), p + 12, sizeof(update.rotation));
			std::memcpy(update.velocity.data(), p + 28, sizeof(update.velocity));
			std::memcpy(update.angular_velocity.data(), p + 40, sizeof(update.angular_velocity));
			std::memcpy(&update.timestamp_us, p + 52, sizeof(update.timestamp_us));
			std::memcpy(&update.flags, p + 60, sizeof(update.flags));

			out = update;
			return read_result::event;
		}

		case message::remove:
			out = remove_event{.id = id};
			return read_result::event;

		case message::click:
		case message::status:
			// Not needed for pose tracking.
			return read_result::timeout;
	}

	return read_result::timeout;
}

} // namespace wivrn::vut
