# Maintaining this fork

This fork carries the Tracker Hub adapter on top of WiVRn. Tracker Hub and its
backends are separate projects, so vendor SDKs are not part of this repository
and upstream merges only need to account for the adapter.

## Branches

- `main-puk06`: stable distribution branch. This is what users should clone.
- Use a feature branch for adapter work and merge it into `main-puk06` when a
  change is ready.

## Merging upstream

```sh
git fetch upstream
git switch main-puk06
git merge upstream/master        # or a release tag such as v26.11
```

Resolve conflicts in the Tracker Hub adapter and the dashboard tracker UI:

- `server/driver/tracker_hub_protocol.{h,cpp}`
- `server/driver/tracker_hub_client.{h,cpp}`
- `server/driver/wivrn_external_tracker.{h,cpp}`
- `server/driver/tracker_hub_source.{h,cpp}`
- `server/driver/wivrn_session.{h,cpp}`
- `common/wivrn_packets.h` and the protocol version
- `dashboard/settings.*`, `dashboard/qml/SettingsPage.qml`, and
  `dashboard/qml/Main.qml`

The headset app and the server must use the same protocol. When testing a
development build, compare the full version string, including the commit
suffix, with the headset app's About screen.

## Build and test

The WiVRn build no longer needs the HTC SDK or any vendor tracker library.

```sh
./Update.sh --no-install
./Update.sh
```

Smoke tests:

1. `systemctl --user status tracker-hub.service`
2. `tracker-hubctl list` shows the configured backend trackers
3. WiVRn log contains `Tracker Hub`
4. `tracker-hubctl calibrate ...` completes and the trackers align
5. VRChat sees the trackers through xrizer

The VUT backend is started by Tracker Hub from its `[backends.vut]`
configuration. See the Tracker Hub documentation for backend setup.

## Releasing

- Tag the stable branch, for example `v26.11-tracker-hub1`.
- Do not include vendor SDKs; they are not part of this repository.
- Include `THIRD_PARTY_LICENSES.md` in release archives.
- Mention that VIVE Hub and the Tracker Hub VUT backend need exclusive access
  to the tracker dongle and cannot run at the same time.

## Licensing checklist

- WiVRn changes: GPL-3.0-or-later.
- Tracker Hub core: GPL-3.0-or-later.
- `tracker-hub-vut`: separate project; HTC SDK license applies.
- xrizer: GPL-3.0-or-later, separate optional runtime.
- OpenVR: BSD-3-Clause.
- Monado: BSL-1.0.
