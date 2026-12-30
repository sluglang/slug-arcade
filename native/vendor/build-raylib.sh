#!/bin/sh
# Builds the vendored raylib as a static library for one platform:
#   build-raylib.sh <platform> <output.a>
# Only the modules slug.arcade uses are compiled; see VENDOR.md.
set -eu

platform=$1
output=$2
here=$(cd "$(dirname "$0")" && pwd)
src="$here/raylib/src"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cc=${CC:-cc}
ar=${AR:-ar}
# The clutch swaps, waits and polls itself, so that the wait is a call of its own.
flags="-O2 -w -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 -DSUPPORT_CUSTOM_FRAME_CONTROL=1 -I$src -I$src/external/glfw/include"
case "$platform" in
  macos-*) flags="$flags -fPIC"; glfw_flags="-x objective-c" ;;
  linux-*) flags="$flags -fPIC -D_GNU_SOURCE -D_GLFW_X11"; glfw_flags="" ;;
  windows-*)
    # The compiler `slug stage` uses there, and LLVM's archiver beside it.
    cc=${CC:-clang}
    ar=${AR:-llvm-ar}
    flags="$flags -D_GLFW_WIN32 -D_CRT_SECURE_NO_WARNINGS"
    glfw_flags=""
    ;;
  *)
    echo "build-raylib.sh: unsupported platform $platform" >&2
    exit 1
    ;;
esac

for unit in rcore rshapes rtextures rtext raudio; do
  # shellcheck disable=SC2086
  "$cc" $flags -c "$src/$unit.c" -o "$work/$unit.o"
done
# shellcheck disable=SC2086
"$cc" $flags $glfw_flags -c "$src/rglfw.c" -o "$work/rglfw.o"

mkdir -p "$(dirname "$output")"
rm -f "$output"
"$ar" rcs "$output" "$work"/*.o
