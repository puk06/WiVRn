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

## Tracker Hub

Tracker acquisition and calibration live in the separate
[Tracker Hub](https://github.com/puk06/tracker-hub) project. This WiVRn
package only contains the generic Tracker Hub adapter; it does not include the
HTC SDK, the VUT bridge, or MoToC.

Install and start Tracker Hub separately:

```sh
systemctl --user enable --now tracker-hub.service
```

The VUT backend is built from
[tracker-hub-vut](https://github.com/puk06/tracker-hub-vut) and configured in
Tracker Hub's `[backends.vut]` section.
