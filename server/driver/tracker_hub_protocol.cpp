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

#include "tracker_hub_protocol.h"

#include <bit>
#include <type_traits>

namespace wivrn::tracker_hub
{

namespace
{

template <typename T>
void append_le(std::vector<uint8_t> & out, T value)
{
	if constexpr (std::is_floating_point_v<T>)
	{
		append_le(out, std::bit_cast<uint32_t>(value));
	}
	else
	{
		using U = std::make_unsigned_t<T>;
		U unsigned_value = static_cast<U>(value);
		for (size_t i = 0; i < sizeof(T); ++i)
			out.push_back(static_cast<uint8_t>(unsigned_value >> (8 * i)));
	}
}

template <typename T>
T read_le(std::span<const uint8_t> bytes, size_t offset)
{
	if (offset + sizeof(T) > bytes.size())
		throw protocol_error("short payload");

	if constexpr (std::is_floating_point_v<T>)
	{
		uint32_t value = 0;
		for (size_t i = 0; i < sizeof(T); ++i)
			value |= uint32_t(bytes[offset + i]) << (8 * i);
		return std::bit_cast<T>(value);
	}
	else
	{
		using U = std::make_unsigned_t<T>;
		U value = 0;
		for (size_t i = 0; i < sizeof(T); ++i)
			value |= U(bytes[offset + i]) << (8 * i);
		return static_cast<T>(value);
	}
}

void append_pose(std::vector<uint8_t> & out, const pose & value)
{
	for (float v: value.position)
		append_le(out, v);
	for (float v: value.orientation)
		append_le(out, v);

	append_le(out, value.relation_flags);
	append_le(out, uint32_t{0});
}

pose read_pose(std::span<const uint8_t> bytes, size_t offset)
{
	pose value;
	for (size_t i = 0; i < 3; ++i)
		value.position[i] = read_le<float>(bytes, offset + i * 4);
	for (size_t i = 0; i < 4; ++i)
		value.orientation[i] = read_le<float>(bytes, offset + 12 + i * 4);
	value.relation_flags = read_le<uint32_t>(bytes, offset + 28);
	return value;
}

} // namespace

std::vector<uint8_t> encode_frame(const frame & value)
{
	if (value.payload.size() > max_payload)
		throw protocol_error("frame payload too large");

	std::vector<uint8_t> out;
	out.reserve(header_size + value.payload.size());

	append_le(out, magic);
	out.push_back(value.version_major);
	out.push_back(value.version_minor);
	append_le(out, static_cast<uint16_t>(value.type));
	append_le(out, static_cast<uint32_t>(value.payload.size()));
	append_le(out, value.sequence);
	out.insert(out.end(), value.payload.begin(), value.payload.end());

	return out;
}

frame decode_frame(std::span<const uint8_t> bytes)
{
	if (bytes.size() < header_size)
		throw protocol_error("frame shorter than header");

	if (read_le<uint32_t>(bytes, 0) != magic)
		throw protocol_error("bad frame magic");

	const uint32_t length = read_le<uint32_t>(bytes, 8);
	if (length > max_payload)
		throw protocol_error("frame payload too large");
	if (bytes.size() != header_size + length)
		throw protocol_error("frame length mismatch");

	frame value;
	value.version_major = bytes[4];
	value.version_minor = bytes[5];
	value.type = static_cast<message_type>(read_le<uint16_t>(bytes, 6));
	value.sequence = read_le<uint64_t>(bytes, 12);
	value.payload.assign(bytes.begin() + header_size, bytes.end());
	return value;
}

std::vector<uint8_t> encode_tracker_pose(const tracker_pose & value)
{
	std::vector<uint8_t> out;
	out.reserve(76);

	append_le(out, value.tracker_index);
	append_le(out, uint16_t{0});
	append_le(out, value.time_ns);
	append_pose(out, value.p);
	for (float v: value.linear_velocity)
		append_le(out, v);
	for (float v: value.angular_velocity)
		append_le(out, v);
	out.push_back(value.battery);
	out.push_back(value.connected ? 1 : 0);
	out.push_back(value.enabled ? 1 : 0);
	out.push_back(0);

	return out;
}

tracker_pose decode_tracker_pose(std::span<const uint8_t> bytes)
{
	if (bytes.size() != 76)
		throw protocol_error("bad tracker pose length");

	tracker_pose value;
	value.tracker_index = read_le<uint16_t>(bytes, 0);
	value.time_ns = read_le<int64_t>(bytes, 4);
	value.p = read_pose(bytes, 12);
	for (size_t i = 0; i < 3; ++i)
		value.linear_velocity[i] = read_le<float>(bytes, 48 + i * 4);
	for (size_t i = 0; i < 3; ++i)
		value.angular_velocity[i] = read_le<float>(bytes, 60 + i * 4);
	value.battery = bytes[72];
	value.connected = bytes[73] != 0;
	value.enabled = bytes[74] != 0;
	return value;
}

std::vector<uint8_t> encode_reference_frame(const reference_frame & value)
{
	std::vector<uint8_t> out;
	out.reserve(124);

	append_le(out, value.time_ns);
	append_le(out, value.reference_space);
	append_le(out, value.flags);
	append_pose(out, value.hmd);
	append_pose(out, value.left);
	append_pose(out, value.right);

	return out;
}

std::vector<uint8_t> cbor_encode(const nlohmann::json & value)
{
	try
	{
		return nlohmann::json::to_cbor(value);
	}
	catch (const std::exception & e)
	{
		throw protocol_error(std::string("CBOR encode: ") + e.what());
	}
}

nlohmann::json cbor_decode(std::span<const uint8_t> bytes)
{
	try
	{
		return nlohmann::json::from_cbor(bytes);
	}
	catch (const std::exception & e)
	{
		throw protocol_error(std::string("CBOR decode: ") + e.what());
	}
}

} // namespace wivrn::tracker_hub
