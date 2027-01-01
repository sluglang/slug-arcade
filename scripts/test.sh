#!/bin/sh
# Stages the native library and runs the headless checks. `SLUG` names the slug to use.
set -eu
cd "$(dirname "$0")/.."
slug=${SLUG:-slug}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

"$slug" stage .
SLUG_ARCADE_HEADLESS=tests/headless.input SLUG_ARCADE_OUT="$out" \
    SLUG_ARCADE_SOUNDS="$out/sounds" "$slug" tests/all.slug

printf '\001\002\003\004\005\006\007\010' | cmp - "$out/frame-2.bin"
echo '1 play beep' | diff - "$out/sounds"

mkdir "$out/canvas"
SLUG_ARCADE_HEADLESS=tests/canvas.input SLUG_ARCADE_OUT="$out/canvas" "$slug" tests/canvas.slug
# A canvas drawn in a dumped frame is written as a picture, the second made.
test -s "$out/canvas/frame-0-texture-2.png"

SLUG_ARCADE_HEADLESS=tests/game.input SLUG_ARCADE_SOUNDS="$out/effects" "$slug" tests/game.slug
printf '0 effect zap 0.50 2.00\n0 loop zap 0.25 1.00\n0 loop zap\n0 stop zap\n' | diff - "$out/effects"
