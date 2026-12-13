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

#include "tracker_hub_client.h"

#include "util/u_logging.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace wivrn
{

namespace
{
void retry_delay(std::stop_token stop)
{
	for (int i = 0; i < 10 && not stop.stop_requested(); ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
}
} // namespace

tracker_hub_client::tracker_hub_client(std::string socket_path, uint16_t slots, listener & listener) :
        socket_path(std::move(socket_path)),
        slots(slots),
        listener_(listener)
{
}

tracker_hub_client::~tracker_hub_client()
{
	stop();
}

void tracker_hub_client::start()
{
	if (thread.joinable())
		return;
	thread = std::jthread([this](std::stop_token stop) { run(stop); });
}

void tracker_hub_client::stop()
{
	thread.request_stop();
	disconnect_socket();
	if (thread.joinable())
		thread.join();
}

bool tracker_hub_client::send_reference_frame(const tracker_hub::reference_frame & value)
{
	return send_frame(tracker_hub::message_type::reference_frame, tracker_hub::encode_reference_frame(value));
}

bool tracker_hub_client::send_set_enabled(const std::string & id, bool enabled)
{
	return send_json(tracker_hub::message_type::set_enabled, {
	                                                                     {"id", id},
	                                                                     {"enabled", enabled},
	                                                             });
}

bool tracker_hub_client::send_set_power(const std::string & id, const std::string & power)
{
	return send_json(tracker_hub::message_type::set_power, {
	                                                               {"id", id},
	                                                               {"power", power},
	                                                       });
}

bool tracker_hub_client::send_set_role(const std::string & id, const std::string & role)
{
	return send_json(tracker_hub::message_type::set_role, {
	                                                              {"id", id},
	                                                              {"role", role},
	                                                      });
}

void tracker_hub_client::run(std::stop_token stop)
{
	while (not stop.stop_requested())
	{
		if (not connect_socket())
		{
			retry_delay(stop);
			continue;
		}

		if (not send_hello())
		{
			disconnect_socket();
			retry_delay(stop);
			continue;
		}

		connected_ = true;
		listener_.tracker_hub_connected();

		while (not stop.stop_requested())
		{
			tracker_hub::frame value;
			const auto result = read_frame(value, 100);

			if (result == read_result::timeout)
				continue;
			if (result == read_result::disconnected)
				break;

			try
			{
				handle_frame(value);
			}
			catch (const std::exception & e)
			{
				U_LOG_W("Tracker Hub: could not handle message: %s", e.what());
			}
		}

		connected_ = false;
		listener_.tracker_hub_disconnected();
		disconnect_socket();
		retry_delay(stop);
	}
}

bool tracker_hub_client::connect_socket()
{
	if (socket_path.empty() or socket_path.size() >= sizeof(sockaddr_un::sun_path))
	{
		U_LOG_W("Tracker Hub: invalid socket path '%s'", socket_path.c_str());
		return false;
	}

	int new_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (new_fd < 0)
		return false;

	sockaddr_un address{};
	address.sun_family = AF_UNIX;
	std::memcpy(address.sun_path, socket_path.c_str(), socket_path.size() + 1);

	if (::connect(new_fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0)
	{
		::close(new_fd);
		return false;
	}

	{
		std::lock_guard lock(send_mutex);
		fd = new_fd;
	}
	return true;
}

void tracker_hub_client::disconnect_socket()
{
	std::lock_guard lock(send_mutex);
	const int current = fd.exchange(-1);
	if (current >= 0)
		::close(current);
	connected_ = false;
}

bool tracker_hub_client::send_hello()
{
	const nlohmann::json hello = {
	        {"protocol", {{"min", tracker_hub::protocol_version}, {"max", tracker_hub::protocol_version}}},
	        {"client", "wivrn"},
	        {"client_version", "local"},
	        {"slots", slots},
	        {"reference_space", "hmd_origin"},
	        {"clock", "monotonic"},
	        {"poses", true},
	        {"features", {"battery", "calibration_status"}},
	};

	if (not send_json(tracker_hub::message_type::hello, hello))
		return false;

	U_LOG_I("Tracker Hub: connected to %s", socket_path.c_str());
	return true;
}

bool tracker_hub_client::send_frame(tracker_hub::message_type type, std::span<const uint8_t> payload)
{
	std::lock_guard lock(send_mutex);
	const int current = fd.load();
	if (current < 0)
		return false;

	const tracker_hub::frame value{
	        .version_major = tracker_hub::version_major,
	        .version_minor = tracker_hub::version_minor,
	        .type = type,
	        .sequence = sequence++,
	        .payload = std::vector<uint8_t>(payload.begin(), payload.end()),
	};

	const auto bytes = tracker_hub::encode_frame(value);
	size_t sent = 0;
	while (sent < bytes.size())
	{
		const ssize_t result = ::send(current, bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
		if (result < 0)
		{
			if (errno == EINTR)
				continue;
			fd = -1;
			connected_ = false;
			::close(current);
			return false;
		}
		if (result == 0)
			return false;
		sent += result;
	}

	return true;
}

bool tracker_hub_client::send_json(tracker_hub::message_type type, const nlohmann::json & value)
{
	return send_frame(type, tracker_hub::cbor_encode(value));
}

tracker_hub_client::io_result tracker_hub_client::recv_exact(void * data, size_t size, int timeout_ms)
{
	auto * out = static_cast<uint8_t *>(data);
	size_t done = 0;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

	while (done < size)
	{
		const int current = fd.load();
		if (current < 0)
			return io_result::disconnected;

		const auto now = std::chrono::steady_clock::now();
		if (now >= deadline)
			return done == 0 ? io_result::timeout : io_result::disconnected;

		pollfd descriptor{
		        .fd = current,
		        .events = POLLIN,
		        .revents = 0,
		};

		const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
		int result;
		do
		{
			result = ::poll(&descriptor, 1, static_cast<int>(remaining));
		} while (result < 0 and errno == EINTR);

		if (result == 0)
			return done == 0 ? io_result::timeout : io_result::disconnected;
		if (result < 0)
			return io_result::disconnected;
		if (descriptor.revents & (POLLERR | POLLNVAL))
			return io_result::disconnected;
		if ((descriptor.revents & POLLHUP) and not(descriptor.revents & POLLIN))
			return io_result::disconnected;
		if (not(descriptor.revents & (POLLIN | POLLHUP)))
			continue;

		const ssize_t received = ::recv(current, out + done, size - done, 0);
		if (received == 0)
			return io_result::disconnected;
		if (received < 0)
		{
			if (errno == EINTR or errno == EAGAIN or errno == EWOULDBLOCK)
				continue;
			return io_result::disconnected;
		}

		done += received;
	}

	return io_result::ok;
}

tracker_hub_client::read_result tracker_hub_client::read_frame(tracker_hub::frame & out, int timeout_ms)
{
	std::array<uint8_t, tracker_hub::header_size> header{};
	const auto header_result = recv_exact(header.data(), header.size(), timeout_ms);
	if (header_result == io_result::timeout)
		return read_result::timeout;
	if (header_result == io_result::disconnected)
		return read_result::disconnected;

	const uint32_t length = uint32_t(header[8]) |
	                        (uint32_t(header[9]) << 8) |
	                        (uint32_t(header[10]) << 16) |
	                        (uint32_t(header[11]) << 24);

	if (length > tracker_hub::max_payload)
		return read_result::disconnected;

	std::vector<uint8_t> bytes(header.begin(), header.end());
	bytes.resize(tracker_hub::header_size + length);
	if (length > 0)
	{
		const auto payload_result = recv_exact(bytes.data() + tracker_hub::header_size, length, timeout_ms);
		if (payload_result != io_result::ok)
			return read_result::disconnected;
	}

	try
	{
		out = tracker_hub::decode_frame(bytes);
	}
	catch (const std::exception & e)
	{
		U_LOG_W("Tracker Hub: invalid frame: %s", e.what());
		return read_result::disconnected;
	}

	return read_result::frame;
}

void tracker_hub_client::handle_frame(const tracker_hub::frame & value)
{
	switch (value.type)
	{
		case tracker_hub::message_type::welcome: {
			const auto welcome = tracker_hub::cbor_decode(value.payload);
			U_LOG_I("Tracker Hub: session %s, protocol %u",
			        welcome.value("session_id", "").c_str(),
			        welcome.value("protocol", 0));
			break;
		}

		case tracker_hub::message_type::tracker_list:
			listener_.tracker_hub_tracker_list(tracker_hub::cbor_decode(value.payload));
			break;

		case tracker_hub::message_type::tracker_state:
			listener_.tracker_hub_tracker_state(tracker_hub::cbor_decode(value.payload));
			break;

		case tracker_hub::message_type::tracker_pose:
			listener_.tracker_hub_tracker_pose(tracker_hub::decode_tracker_pose(value.payload));
			break;

		case tracker_hub::message_type::calibration_status:
			listener_.tracker_hub_calibration_status(tracker_hub::cbor_decode(value.payload));
			break;

		case tracker_hub::message_type::error: {
			const auto error = tracker_hub::cbor_decode(value.payload);
			U_LOG_W("Tracker Hub: %s: %s",
			        error.value("code", "error").c_str(),
			        error.value("message", "").c_str());
			break;
		}

		case tracker_hub::message_type::ping:
			send_frame(tracker_hub::message_type::pong, {});
			break;

		default:
			break;
	}
}

} // namespace wivrn
