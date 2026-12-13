# Third-party licenses

This repository is a fork of WiVRn with a generic Tracker Hub adapter. Vendor
tracker SDKs are **not** part of this repository; they live in the separate
backend projects.

## WiVRn

WiVRn is licensed under the GNU General Public License, version 3 or later.
See `COPYING`.

## Tracker Hub

Tracker Hub and its VUT backend are separate projects:

- https://github.com/puk06/tracker-hub
- https://github.com/puk06/tracker-hub-vut

Tracker Hub core is GPL-3.0-or-later. The VUT backend links HTC's Ultimate
Tracker SDK and is governed by the SDK license. The SDK library
(`libultimate-tracker.so`) is not included in this repository and must not be
redistributed with WiVRn.

`VIVE`, `HTC`, and related names are trademarks of HTC Corporation. The Tracker
Hub projects are unofficial and are not endorsed by HTC.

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

WiVRn also uses libraries such as nlohmann/json, Eigen, Vulkan-Headers, and
FFmpeg. Their licenses are the ones declared by those projects and by the
WiVRn build system.
