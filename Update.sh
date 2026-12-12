#!/usr/bin/env bash
#
# Build WiVRn from this working tree and install it as a local pacman package.
# The package provides the server, the dashboard, the OpenXR runtime, the
# .desktop file, icons, systemd user unit and firewalld service, just like the
# regular Arch package.

set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")" && pwd)"
PKGBUILD_DIR="$SCRIPT_DIR/packaging/arch-local"
BUILD_DIR="$SCRIPT_DIR/build-local"
MAKEPKG_BUILDDIR="$SCRIPT_DIR/build-local-makepkg"
PKGDEST="$SCRIPT_DIR/build-local-pkg"
PKGNAME="wivrn-local"

DO_PULL=0
DO_CLEAN=0
DO_INSTALL=1
INSTALL_DEPS=0
ASSUME_YES=0

usage() {
	cat <<EOF
Usage: $(basename -- "$0") [options]

Build the current WiVRn checkout and install it as the pacman package
"$PKGNAME" (server + dashboard + OpenXR runtime).

Options:
  --pull          Run "git pull --ff-only" before building
  --clean         Remove build directories and the package output before building
  --no-install    Only build the package, do not install it
  --install-deps  Install missing dependencies without asking
  -y, --yes       Do not ask before replacing conflicting WiVRn packages
  -h, --help      Show this help

Examples:
  ./Update.sh                 # rebuild and install
  ./Update.sh --clean         # clean rebuild and install
  ./Update.sh --pull          # update the branch, then rebuild and install
  ./Update.sh --no-install    # only produce build-local-pkg/*.pkg.tar.zst
EOF
}

while (($#)); do
	case "$1" in
		--pull) DO_PULL=1 ;;
		--clean) DO_CLEAN=1 ;;
		--no-install) DO_INSTALL=0 ;;
		--install-deps) INSTALL_DEPS=1 ;;
		-y|--yes) ASSUME_YES=1 ;;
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
	echo "Run this script as your normal user, not as root (makepkg refuses to run as root)." >&2
	exit 1
fi

for cmd in git cmake ninja makepkg pacman; do
	if ! command -v "$cmd" >/dev/null 2>&1; then
		echo "Required command not found: $cmd" >&2
		exit 1
	fi
done

if [[ $DO_PULL -eq 1 ]]; then
	echo "==> Pulling current branch"
	git -C "$SCRIPT_DIR" pull --ff-only
fi

if [[ $DO_CLEAN -eq 1 ]]; then
	echo "==> Removing build directories"
	rm -rf -- "$BUILD_DIR" "$MAKEPKG_BUILDDIR" "$PKGDEST"
fi

# Read the dependency lists from PKGBUILD so they stay in sync.
mapfile -t required_deps < <(
	set +u
	startdir="$PKGBUILD_DIR"
	# shellcheck disable=SC1091
	source "$PKGBUILD_DIR/PKGBUILD"
	printf '%s\n' "${depends[@]}" "${makedepends[@]}"
)

mapfile -t missing_deps < <(pacman -T "${required_deps[@]}" 2>/dev/null || true)

if ((${#missing_deps[@]})); then
	echo "==> Missing dependencies:"
	printf '    %s\n' "${missing_deps[@]}"

	if [[ $INSTALL_DEPS -eq 0 ]]; then
		if [[ -t 0 ]]; then
			read -r -p "Install them with pacman now? [Y/n] " answer || answer=""
			case "${answer:-Y}" in
				[Yy]*) INSTALL_DEPS=1 ;;
				*)
					echo "Install them manually:" >&2
					echo "  sudo pacman -S --needed ${missing_deps[*]}" >&2
					exit 1
					;;
			esac
		else
			echo "Install them manually:" >&2
			echo "  sudo pacman -S --needed ${missing_deps[*]}" >&2
			exit 1
		fi
	fi
fi

if [[ $INSTALL_DEPS -eq 1 ]] && ((${#missing_deps[@]})); then
	echo "==> Installing missing dependencies"
	sudo pacman -S --needed --noconfirm -- "${missing_deps[@]}"
fi

echo "==> Building $PKGNAME"
mkdir -p -- "$PKGDEST"
(
	cd -- "$PKGBUILD_DIR"
	BUILDDIR="$MAKEPKG_BUILDDIR" PKGDEST="$PKGDEST" makepkg --force --noconfirm
)

mapfile -t built_packages < <(
	find "$PKGDEST" -maxdepth 1 -type f -name "${PKGNAME}-*.pkg.tar.*" -printf '%T@ %p\n' \
		| sort -n \
		| cut -d' ' -f2-
)

if ((${#built_packages[@]} == 0)); then
	echo "No package was produced in $PKGDEST" >&2
	exit 1
fi

pkgfile="${built_packages[-1]}"
echo "==> Built: $pkgfile"

if [[ $DO_INSTALL -eq 1 ]]; then
	# These packages would conflict with wivrn-local. Remove them explicitly
	# instead of relying on pacman's --noconfirm conflict handling.
	conflicting=()
	installed_packages="$(pacman -Qq)"
	for p in wivrn-dashboard wivrn-server lib32-wivrn-server wivrn-full-git wivrn-multilib-git; do
		# `pacman -Qq <name>` also resolves provides and would report wivrn-local
		# for wivrn-server/wivrn-dashboard, which then makes `pacman -Rns` fail
		# with "target not found". Match real package names only.
		if grep -Fxq -- "$p" <<<"$installed_packages"; then
			conflicting+=("$p")
		fi
	done

	if ((${#conflicting[@]})); then
		echo "==> Conflicting packages are installed: ${conflicting[*]}"
		if [[ $ASSUME_YES -eq 0 ]]; then
			if [[ -t 0 ]]; then
				read -r -p "Remove them and replace with $PKGNAME? [Y/n] " answer || answer=""
				case "${answer:-Y}" in
					[Yy]*) ;;
					*) echo "Aborted."; exit 1 ;;
				esac
			else
				echo "Remove them manually, then run this script again:" >&2
				echo "  sudo pacman -Rns ${conflicting[*]}" >&2
				exit 1
			fi
		fi
		sudo pacman -Rns --noconfirm -- "${conflicting[@]}"
	fi

	echo "==> Installing $PKGNAME"
	sudo pacman -U --noconfirm -- "$pkgfile"

	if command -v systemctl >/dev/null 2>&1; then
		systemctl --user daemon-reload >/dev/null 2>&1 || true
	fi

	echo
	echo "Installed: $(pacman -Q "$PKGNAME" 2>/dev/null || true)"
	echo "Restart wivrn-dashboard (and wivrn-server if it is running) to use the new build."
else
	echo
	echo "Not installed. Install manually with:"
	echo "  sudo pacman -U -- '$pkgfile'"
fi
