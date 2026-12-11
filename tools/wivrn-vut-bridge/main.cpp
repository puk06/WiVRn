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

#include "ultimate_tracker.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

namespace
{
volatile std::sig_atomic_t stop_requested = 0;

void signal_handler(int)
{
	stop_requested = 1;
}

class tracker_logger : public vive::ITrackerSubscriber
{
	void ServerStart() override
	{
		std::printf("[ServerStart]\n");
		std::fflush(stdout);
	}

	void ServerStop() override
	{
		std::printf("[ServerStop]\n");
		std::fflush(stdout);
	}

	void Add(uint32_t tracker_id, char const * name) override
	{
		std::printf("[Add] id=%u name=%s\n", tracker_id, (name && name[0]) ? name : "no_name");
		std::fflush(stdout);
	}

	void Update(vive::TrackerData const &) override
	{
		// Poses are delivered to IPC clients by the SDK server.
	}

	void Click(uint32_t, int, int) override
	{
	}

	void Remove(uint32_t tracker_id) override
	{
		std::printf("[Remove] id=%u\n", tracker_id);
		std::fflush(stdout);
	}

	void CommandResponse(vive::TrackerCommandResponse const &) override
	{
	}
};
} // namespace

int main(int argc, char ** argv)
{
	std::printf("wivrn-vut-bridge (VIVE Ultimate Tracker SDK %s)\n", vive::GetVersion());
	std::printf("This starts the tracker server without VIVE Hub.\n");
	std::fflush(stdout);

	std::signal(SIGINT, signal_handler);
	std::signal(SIGTERM, signal_handler);

	tracker_logger logger;

	if (not vive::StartTrackerServer(argc, argv))
	{
		std::fprintf(stderr,
		             "Failed to start the VIVE Ultimate Tracker server.\n"
		             "Close VIVE Hub and check that the tracker dongle is connected\n"
		             "and accessible by the current user.\n");
		return 1;
	}

	std::printf("Tracker server started; IPC socket: /tmp/vive_tracker.sock\n");
	std::fflush(stdout);

	while (not stop_requested)
		std::this_thread::sleep_for(std::chrono::milliseconds(100));

	vive::StopTrackerServer();
	std::printf("Tracker server stopped.\n");
	return 0;
}
