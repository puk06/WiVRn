# Local Arch package

`../../Update.sh` builds the current checkout and installs it as the package
`wivrn-local`. It contains the same things as the `wivrn-server` and
`wivrn-dashboard` AUR packages:

- `/usr/bin/wivrn-server`, `/usr/bin/wivrn-dashboard`, `wivrnctl`
- `/usr/lib/wivrn/libopenxr_wivrn.so` and `libmonado_wivrn.so`
- `/usr/share/openxr/1/openxr_wivrn.json`
- `/usr/lib/systemd/user/wivrn.service`
- `/usr/share/applications/io.github.wivrn.wivrn.desktop`
- icons, AppStream metadata and the firewalld service

The package conflicts with `wivrn-server`, `wivrn-dashboard` and the `-git`
variants, so `Update.sh` removes those before installing. `../../Uninstall.sh`
removes `wivrn-local` again.

The build is 64-bit only. If 32-bit OpenXR applications are needed, a separate
`lib32-wivrn-local` package has to be built with `-m32` and
`CMAKE_INSTALL_LIBDIR=lib32`, similarly to the `lib32-wivrn-server` AUR
package.

## VIVE Ultimate Tracker support

This fork also installs:

- `/usr/bin/wivrn-vut-bridge`
- `/usr/bin/wivrn-vut-calibrate`
- `/usr/lib/wivrn/libultimate-tracker.so`
- `/usr/lib/systemd/user/wivrn-vut-bridge.service`

The build uses the VIVE Ultimate Tracker SDK checkout selected by
`VUT_SDK_DIR` (default: `../vive-ultimate-tracker-sdk` relative to the
repository):

```sh
VUT_SDK_DIR=/path/to/vive-ultimate-tracker-sdk ./Update.sh
systemctl --user enable --now wivrn-vut-bridge
```

HTC's `libultimate-tracker.so` is included only in this local package and is
governed by the VIVE Product EULA. Do not redistribute the resulting package or
the library. VIVE Hub and `wivrn-vut-bridge` cannot run at the same time.
