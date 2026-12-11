if(WIVRN_BUILD_DISSECTOR)
	add_subdirectory(wireshark)
endif()

if (WIVRN_BUILD_WIVRNCTL)
	add_subdirectory(wivrnctl)
endif()

if (WIVRN_BUILD_SERVER)
	install(PROGRAMS wivrn-vut-calibrate DESTINATION bin)
endif()

if (WIVRN_BUILD_VUT_BRIDGE)
	add_subdirectory(wivrn-vut-bridge)
endif()
