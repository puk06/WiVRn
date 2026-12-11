# Standalone VIVE Ultimate Tracker bridge server.
#
# This target links HTC's prebuilt SDK library. It is intentionally separate
# from wivrn-server: WiVRn itself only speaks the SDK IPC protocol and never
# links against libultimate-tracker.so.

if(NOT EXISTS "${ULTIMATE_TRACKER_SDK_DIR}/include/ultimate_tracker.h")
	message(FATAL_ERROR
		"ULTIMATE_TRACKER_SDK_DIR does not contain include/ultimate_tracker.h: "
		"${ULTIMATE_TRACKER_SDK_DIR}")
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)")
	set(_vut_arch arm64)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)")
	set(_vut_arch x64)
else()
	message(FATAL_ERROR
		"Unsupported architecture for the VIVE Ultimate Tracker SDK: "
		"${CMAKE_SYSTEM_PROCESSOR}")
endif()

set(_vut_lib
	"${ULTIMATE_TRACKER_SDK_DIR}/bin/linux/${_vut_arch}/libultimate-tracker.so")

if(NOT EXISTS "${_vut_lib}")
	message(FATAL_ERROR "VIVE Ultimate Tracker SDK library not found: ${_vut_lib}")
endif()

add_library(ultimate-tracker SHARED IMPORTED)
set_target_properties(ultimate-tracker PROPERTIES
	IMPORTED_LOCATION "${_vut_lib}"
	INTERFACE_INCLUDE_DIRECTORIES "${ULTIMATE_TRACKER_SDK_DIR}/include")

add_executable(wivrn-vut-bridge main.cpp)
target_link_libraries(wivrn-vut-bridge PRIVATE ultimate-tracker)
target_compile_features(wivrn-vut-bridge PRIVATE cxx_std_20)

set_target_properties(wivrn-vut-bridge PROPERTIES
	BUILD_RPATH "${ULTIMATE_TRACKER_SDK_DIR}/bin/linux/${_vut_arch}"
	INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}/wivrn"
	INSTALL_RPATH_USE_LINK_PATH FALSE)

install(TARGETS wivrn-vut-bridge RUNTIME DESTINATION bin)
install(FILES "${_vut_lib}" DESTINATION "${CMAKE_INSTALL_LIBDIR}/wivrn")
install(FILES wivrn-vut-bridge.service DESTINATION lib/systemd/user)
