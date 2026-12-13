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
#include <nlohmann/json.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace wivrn::tracker_hub
{

// Wire protocol 1.0. See tracker-hub/docs/protocol.md.
constexpr uint32_t magic = 0x4255'4854;
constexpr uint8_t version_major = 1;
constexpr uint8_t version_minor = 0;
constexpr uint16_t protocol_version = 1;
constexpr size_t header_size = 20;
constexpr size_t max_payload = 65'536;

// OpenXR XrSpaceLocationFlags bit order. Monado uses a different order and
// adapters must translate.
constexpr uint32_t orientation_valid = 1u << 0;
constexpr uint32_t position_valid = 1u << 1;
constexpr uint32_t orientation_tracked = 1u << 2;
constexpr uint32_t position_tracked = 1u << 3;
constexpr uint32_t linear_velocity_valid = 1u << 4;
constexpr uint32_t angular_velocity_valid = 1u << 5;

constexpr uint8_t battery_unknown = 0xFF;

constexpr uint32_t reference_space_hmd_origin = 0;
constexpr uint32_t reference_space_stage = 1;

constexpr uint32_t reference_flag_hmd = 1u << 0;
constexpr uint32_t reference_flag_left = 1u << 1;
constexpr uint32_t reference_flag_right = 1u << 2;

enum class message_type : uint16_t
{
	// Consumer protocol.
	hello = 0x0001,
	welcome = 0x0002,
	error = 0x0003,
	bye = 0x0004,
	tracker_list = 0x0010,
	tracker_pose = 0x0011,
	tracker_state = 0x0012,
	tracker_removed = 0x0013,
	set_enabled = 0x0020,
	set_power = 0x0021,
	set_role = 0x0022,
	calibrate = 0x0030,
	cancel_calibration = 0x0031,
	calibration_status = 0x0032,
	reference_frame = 0x0040,
	ping = 0x0050,
	pong = 0x0051,

	// Backend protocol.
	backend_hello = 0x0101,
	backend_welcome = 0x0102,
	backend_error = 0x0103,
	backend_bye = 0x0104,
	source_info = 0x0110,
	tracker_added = 0x0111,
	backend_tracker_pose = 0x0112,
	backend_tracker_state = 0x0113,
	backend_tracker_removed = 0x0114,
	backend_control = 0x0120,
	backend_shutdown = 0x01F0,
};

struct protocol_error : std::runtime_error
{
	using std::runtime_error::runtime_error;
};

struct pose
{
	std::array<float, 3> position{};
	std::array<float, 4> orientation{0, 0, 0, 1};
	uint32_t relation_flags = 0;
};

struct tracker_pose
{
	uint16_t tracker_index = 0;
	int64_t time_ns = 0;
	pose p;
	std::array<float, 3> linear_velocity{};
	std::array<float, 3> angular_velocity{};
	uint8_t battery = battery_unknown;
	bool connected = false;
	bool enabled = false;
};

struct reference_frame
{
	int64_t time_ns = 0;
	uint32_t reference_space = reference_space_hmd_origin;
	uint32_t flags = 0;
	pose hmd;
	pose left;
	pose right;
};

struct frame
{
	uint8_t version_major = tracker_hub::version_major;
	uint8_t version_minor = tracker_hub::version_minor;
	message_type type = message_type::ping;
	uint64_t sequence = 0;
	std::vector<uint8_t> payload;
};

std::vector<uint8_t> encode_frame(const frame & value);
frame decode_frame(std::span<const uint8_t> bytes);

std::vector<uint8_t> encode_tracker_pose(const tracker_pose & value);
tracker_pose decode_tracker_pose(std::span<const uint8_t> bytes);

std::vector<uint8_t> encode_reference_frame(const reference_frame & value);

std::vector<uint8_t> cbor_encode(const nlohmann::json & value);
nlohmann::json cbor_decode(std::span<const uint8_t> bytes);

} // namespace wivrn::tracker_hub
