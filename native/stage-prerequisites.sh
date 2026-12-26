#!/bin/sh
# Run by `slug stage` from the clutch root: the shim links
# the vendored raylib, so build it first.
set -eu
sh native/vendor/build-raylib.sh "$1" "native/$1/libraylib.a"
