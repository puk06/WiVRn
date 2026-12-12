# VIVE Ultimate Tracker bridge

This document records the investigation and design of the `wivrn-vut-bridge`
feature: exposing HTC VIVE Ultimate Trackers as generic trackers in WiVRn on
Linux.

## Motivation

VIVE Ultimate Trackers are paired and mapped with VIVE Hub, but VIVE Hub does not
expose their poses to other applications. The VIVE Ultimate Tracker SDK provides
a tracker server and an IPC protocol that can deliver the poses to a separate
process. WiVRn can then present those poses as generic `xrt_device`s.

The HTC SDK library must not be linked into WiVRn. The SDK is therefore used
either by an external tracker server (for example `tracker_demo`) or by a
separate helper process, while WiVRn only speaks the IPC protocol.

## Sockets used by VIVE Hub and the SDK

Observed on Linux with VIVE Hub running:

| Path | Type | Owner | Purpose |
| --- | --- | --- | --- |
| `/tmp/vut.sock` | `SOCK_SEQPACKET` | `tracker_server` | VIVE Hub internal socket |
| `/run/user/1000/tracker_server.sock` | `SOCK_STREAM` | `tracker_server` | VIVE Hub internal socket |
| `/run/user/1000/TrackerNamedPipe.sock` | `SOCK_STREAM` | `tracker_server` | VIVE Hub internal socket |
| `/tmp/vive_tracker.sock` | `SOCK_STREAM` | SDK tracker server | SDK IPC, created only while an SDK server runs |

Connecting to `/tmp/vut.sock` with `SOCK_SEQPACKET` succeeds but delivers no
data. It is not the SDK IPC protocol described by
`tracker_ipc_client_ref.py`, which uses `SOCK_STREAM` on
`/tmp/vive_tracker.sock`.

## Verified SDK path

VIVE Hub and an SDK tracker server cannot run at the same time because both own
the trackers. The following sequence was verified:

1. Stop VIVE Hub (`vivehub`, which spawns `tracker_server --foreground`).
2. Build and start `demo/tracker_demo.cpp` from the SDK.
3. Read poses with `tracker_ipc_client_ref.py`.

The demo binary was built in a separate directory:

```sh
cmake -S . -B build-vut-bridge -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-vut-bridge --target tracker_demo
LD_LIBRARY_PATH="$PWD/bin/linux/x64" \
    ./build-vut-bridge/demo/tracker_demo
```

The viewer targets need extra dependencies (`glew`, OpenCV) and are not needed
for pose acquisition.

### Observed data

With three paired trackers, the IPC server reported:

- tracker IDs 0, 3 and 4 (the SDK supports IDs 0 to 4)
- `Add` events carrying the tracker serial number
- states `Syncing` briefly after start, then `Ready`
- update rate around 125 Hz per tracker
- battery around 96%
- `Timestamp_us` as Unix epoch microseconds, monotonically increasing
- positions in meters, right-handed, +X forward, +Y left, +Z up (Isaac Sim
  convention, as documented by the SDK)
- orientation as `(qx, qy, qz, qw)`
- `Flags` observed as `0x12` and `0x52`; `0x40` is `TrackerFlag_IsHostTracker`,
  `0x10` is `TrackerFlag_PoseStable`, and the low 3 bits are the pose state mask

Example pose (id 0):

```
loc = ( 0.8206,  0.5700, -3.0020) m
rot = (-0.4391, -0.3346, -0.7590,  0.3449)  # qx, qy, qz, qw
```

## IPC wire format

The reference client and the SDK header agree on this layout:

```
struct TrackerIPCHeader {  // 16 bytes, packed
    uint32_t Id;
    uint8_t  Msg;
    uint8_t  Payload;
    uint8_t  Params[10];
};
```

Message types: `Stop=0`, `Start=1`, `Add=2`, `Update=3`, `Click=4`,
`Remove=5`, `Status=6`.

`Update` payload (at least 64 bytes):

```
float   Location[3];
float   Rotation[4];        // qx, qy, qz, qw
float   Velocity[3];
float   AngularVelocity[3];
int64_t Timestamp_us;
uint32_t Flags;
```

`Params[0]` is the tracker state, `Params[3]` is the battery percentage.

The bridge only reads events. It does not send commands, so state-changing
commands (`Pairing`, `Unpair`, `Restart`, `PowerOff`, `Setup`) are never issued.

## Planned WiVRn integration

1. An IPC reader thread in the WiVRn server connects to
   `/tmp/vive_tracker.sock` and decodes `Add`, `Update` and `Remove` events.
2. A fixed number of generic `xrt_device`s is registered as
   `XRT_DEVICE_TYPE_GENERIC_TRACKER` with
   `XRT_INPUT_GENERIC_TRACKER_POSE`.
3. SDK timestamps are converted to the local monotonic `XrTime` domain.
4. SDK coordinates are converted from the Isaac Sim convention to OpenXR
   (X right, Y up, -Z forward).
5. All VUT devices use a dedicated `xrt_tracking_origin` named
   `VIVE Ultimate Tracker`. This lets MoToC adjust the tracker map origin
   without moving the headset or controller origins.
6. The device remains registered across disconnects and is marked disabled
   while no data is available.

## Bridge server

The optional `wivrn-vut-bridge` executable starts the HTC SDK tracker server
without VIVE Hub:

```sh
wivrn-vut-bridge
```

Close VIVE Hub first. The helper creates `/tmp/vive_tracker.sock`, which WiVRn
reads. It links HTC's `libultimate-tracker.so`; `wivrn-server` does not. The
library is installed to `/usr/lib/wivrn` for local packages and is not
redistributed by WiVRn itself.

A systemd user unit is installed with the package:

```sh
systemctl --user enable --now wivrn-vut-bridge
```

Stop it before opening VIVE Hub, because both need exclusive access to the
tracker dongle:

```sh
systemctl --user stop wivrn-vut-bridge
```

Start it again after closing VIVE Hub. Logs are available with
`journalctl --user -u wivrn-vut-bridge -f`.

The helper is built with:

```sh
cmake -S . -B build -DWIVRN_BUILD_VUT_BRIDGE=ON \
    -DULTIMATE_TRACKER_SDK_DIR=/path/to/vive-ultimate-tracker-sdk
```

Without this helper, the SDK's `demo/tracker_demo` can be used as the server
for development.

## Runtime behavior

- SDK timestamps are Unix epoch microseconds. WiVRn converts them to the local
  monotonic `XrTime` domain and refreshes the epoch-to-monotonic offset
  periodically so a system clock adjustment does not break tracking.
- A tracker that stops receiving updates for one second is marked disconnected.
  It becomes active again at the next valid update, including when it is
  powered on after the session has already started.
- If the tracker IPC server disconnects, all VUT devices are marked disconnected
  and the reader reconnects automatically. A restarted tracker server
  re-populates the devices with `Add` events and poses.
- A saved one-shot calibration is re-applied when a new WiVRn session starts.
- While a session is running, the dashboard lists every configured tracker and
  lets each one be enabled or disabled without restarting the server. Disabled
  trackers keep their device slot but report no pose, so applications such as
  xrizer see them as disconnected until they are enabled again or reconnect.

## Calibration with MoToC

The tracker map has its own origin. Use
[MoToC](https://github.com/galister/motoc) to align it with the WiVRn play
space:

```sh
motoc calibrate --src "WiVRn HMD" --dst "vut-3"
```

Hold the selected tracker firmly against the headset and move slowly until
calibration finishes. The tracker serial is shown by `motoc show` under the
`VIVE Ultimate Tracker` origin.

If the same tracker stays attached to the headset, continuous mode can be used:

```sh
motoc calibrate --continue --src "WiVRn HMD" --dst "vut-3"
```

For a later session, re-apply the saved calibration with:

```sh
motoc continue
```

MoToC stores the calibration. For a one-shot tracking-origin calibration, the
`wivrn-vut-calibrate` helper also copies it to
`$XDG_CONFIG_HOME/wivrn/vut-calibration.json`; WiVRn applies that offset to the
VUT origin when a session starts. Without a saved calibration (or a running
continuous calibration), the VUT origin starts at identity and the tracker
poses are in the raw map frame.

### Calibration helper

The server package installs `wivrn-vut-calibrate`, a small wrapper around
MoToC:

```sh
wivrn-vut-calibrate --tracker vut-3
```

The wrapper lists the `VIVE Ultimate Tracker` origin and its devices. If
several trackers are present it asks which one will be held. Hold that tracker
together with the selected controller and draw figure eights while it samples.

Useful options:

- `--controller right` selects the right controller (default: left).
- `--reset` resets the tracker origin before calibrating.
- `--maintain` keeps adjusting the offset after calibration; use it only when
  the tracker stays firmly attached to the controller or HMD.
- `--continue` re-applies the last saved calibration after a WiVRn restart.
- `--tui` opens the MoToC terminal UI instead of the command-line flow.

MoToC must be installed separately:

```sh
cargo install motoc
```

On Arch, the AUR package `motoc-git` is also available. The helper does not
install MoToC automatically and does not require root.

The feature is opt-in through the server configuration so that a stock WiVRn
does not advertise phantom trackers.
