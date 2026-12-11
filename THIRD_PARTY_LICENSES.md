# Third-party licenses

This repository is a fork of WiVRn with an additional VIVE Ultimate Tracker
bridge. The following components have their own licenses. This file is a
summary, not legal advice; the license files shipped with each component take
precedence.

## WiVRn

WiVRn itself is licensed under the GNU General Public License, version 3 or
later. See `COPYING`.

## VIVE Ultimate Tracker SDK (HTC)

The bridge helper includes `ultimate_tracker.h` from HTC's VIVE Ultimate
Tracker SDK. That header is licensed under the Apache License 2.0:

- https://github.com/ViveRoboticsSoftware/vive-ultimate-tracker-sdk

The prebuilt `libultimate-tracker.so` and the tracker setup tool are governed by
the **VIVE Product EULA**, not by the Apache License:

- https://dl.vive.com/EULA/unified_eula_20230721_eng.pdf

The SDK library is **not** part of this repository and must not be
redistributed by this project. Builds and local packages use the library from a
user-provided SDK checkout. If you publish binaries or packages, do not include
`libultimate-tracker.so`; ask users to obtain it from HTC and accept the EULA.

`VIVE`, `HTC`, and related names are trademarks of HTC Corporation. This
project is unofficial and is not endorsed by HTC.

## MoToC

`wivrn-vut-calibrate` is a convenience wrapper around MoToC (Monado Tracking
Origin Calibrator):

- https://github.com/galister/motoc

MoToC is licensed under the GNU General Public License, version 3 only. It is a
separate executable and is not bundled with this fork. Install it separately
(for example with `cargo install motoc`, or the `motoc-git` AUR package).

## xrizer

OpenVR games such as VRChat can use xrizer as the OpenVR-to-OpenXR layer:

- https://github.com/Supreeeme/xrizer

xrizer is licensed under the GNU General Public License, version 3 or later. It
is a separate runtime and is not bundled with this fork.

## OpenVR

The OpenVR SDK headers and runtime interface are licensed under the BSD
3-Clause license:

- https://github.com/ValveSoftware/openvr

## Monado

WiVRn uses Monado as its OpenXR runtime infrastructure. Monado is licensed
under the Boost Software License 1.0:

- https://gitlab.freedesktop.org/monado/monado

## Other dependencies

WiVRn and the bridge helper also use libraries such as nlohmann/json, Eigen,
Vulkan-Headers, and FFmpeg. Their licenses are the ones declared by those
projects and by the WiVRn build system.
