#!/usr/bin/env bash
#
# Uninstall the locally built WiVRn package created by Update.sh.
# User configuration in ~/.config/wivrn and ~/.local/state/wivrn is kept.

set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build-local"
MAKEPKG_BUILDDIR="$SCRIPT_DIR/build-local-makepkg"
PKGDEST="$SCRIPT_DIR/build-local-pkg"
PKGNAME="wivrn-local"

ASSUME_YES=0
PURGE=0

usage() {
	cat <<EOF
Usage: $(basename -- "$0") [options]

Remove the "$PKGNAME" package installed by Update.sh.

Options:
  -y, --yes   Do not ask for confirmation
  --purge     Also remove the build directories and package output
  -h, --help  Show this help
EOF
}

while (($#)); do
	case "$1" in
		-y|--yes) ASSUME_YES=1 ;;
		--purge) PURGE=1 ;;
		-h|--help) usage; exit 0 ;;
		*)
			echo "Unknown option: $1" >&2
			usage >&2
			exit 1
			;;
	esac
	shift
done

if [[ $EUID -eq 0 ]]; then
	echo "Run this script as your normal user, not as root." >&2
	exit 1
fi

if ! command -v pacman >/dev/null 2>&1; then
	echo "pacman not found; this script is for Arch Linux." >&2
	exit 1
fi

if pacman -Qq "$PKGNAME" >/dev/null 2>&1; then
	if [[ $ASSUME_YES -eq 0 ]]; then
		read -r -p "Uninstall $PKGNAME? [y/N] " answer || answer=""
		case "$answer" in
			[Yy]*) ;;
			*) echo "Cancelled."; exit 0 ;;
		esac
	fi

	echo "==> Removing $PKGNAME"
	sudo pacman -Rns --noconfirm -- "$PKGNAME"

	if command -v systemctl >/dev/null 2>&1; then
		systemctl --user daemon-reload >/dev/null 2>&1 || true
	fi
else
	echo "$PKGNAME is not installed."
fi

if [[ $PURGE -eq 1 ]]; then
	echo "==> Removing build artifacts"
	rm -rf -- "$BUILD_DIR" "$MAKEPKG_BUILDDIR" "$PKGDEST"
fi

cat <<'EOF'

Note:
  - Your WiVRn settings in ~/.config/wivrn were not removed.
  - If WiVRn is still the active OpenXR runtime, check for stale symlinks:
      ~/.config/openxr/1/active_runtime*.json
    The server normally restores them when it exits.
EOF
