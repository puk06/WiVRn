# Maintaining this fork

This fork keeps the VIVE Ultimate Tracker support on top of WiVRn. The goal is
to merge upstream regularly without carrying unrelated local changes in the
feature commits.

## Branches

- `main-puk06`: stable distribution branch. This is what users should clone.
  It contains the local Arch build scripts and the VUT feature.
- `feature/vut-bridge`: development branch for VUT changes. Merge it into
  `main-puk06` when a change is ready.

For a small fix it is also fine to work directly on `main-puk06`, but keeping
VUT work on the feature branch makes upstream merges easier to review.

## Merging upstream

```sh
git fetch upstream
git switch main-puk06
git merge upstream/master        # or a release tag such as v26.11
git switch feature/vut-bridge
git merge main-puk06
```

Resolve conflicts in the VUT files, then rebuild and test.

If upstream changes the wire protocol or the device lifecycle, check:

- `common/wivrn_packets.h` and `common/protocol_version.h`
- `server/driver/wivrn_session.{h,cpp}`
- `server/driver/wivrn_generic_tracker.{h,cpp}`
- the tracker list and roles in Monado

The headset app and the server must use the same protocol. When testing a
development build, compare the full version string, including the commit
suffix, with the headset app's About screen.

## Build and test

```sh
export VUT_SDK_DIR=/path/to/vive-ultimate-tracker-sdk
./Update.sh --no-install
./Update.sh
```

The package build needs the HTC SDK checkout. The helper is enabled with:

```sh
-DWIVRN_BUILD_VUT_BRIDGE=ON
-DULTIMATE_TRACKER_SDK_DIR="$VUT_SDK_DIR"
```

Smoke tests:

1. `systemctl --user status wivrn-vut-bridge`
2. `/tmp/vive_tracker.sock` exists
3. WiVRn log contains `Creating 5 VIVE Ultimate Trackers` and
   `first pose received`
4. `wivrn-vut-calibrate --list` shows the `VIVE Ultimate Tracker` origin
5. VRChat sees the trackers

## Releasing

- Tag the stable branch, for example `v26.11-vut1`.
- Do not publish packages or archives containing HTC's
  `libultimate-tracker.so`. Users must obtain it from HTC and accept the VIVE
  Product EULA.
- Include `THIRD_PARTY_LICENSES.md` in release archives.
- Mention that VIVE Hub and `wivrn-vut-bridge` need exclusive access to the
  tracker dongle and cannot run at the same time.

## Licensing checklist

- WiVRn changes: GPL-3.0-or-later.
- New WiVRn source files: keep the GPL-3 header.
- `wivrn-vut-calibrate`: GPL-3.0-or-later; MoToC is a separate GPL-3.0-only
  dependency.
- HTC SDK header: Apache-2.0.
- HTC SDK library: VIVE Product EULA, not redistributable.
- xrizer: GPL-3.0-or-later, separate optional runtime.
- OpenVR: BSD-3-Clause.
- Monado: BSL-1.0.
