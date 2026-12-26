#!/bin/sh
# Stages the clutch and runs the headless checks. `SLUG` names the slug to use.
set -eu
cd "$(dirname "$0")/.."
slug=${SLUG:-slug}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

"$slug" stage clutch/slug-arcade.clutch
SLUG_ARCADE_HEADLESS=tests/headless.input SLUG_ARCADE_OUT="$out" \
    SLUG_ARCADE_SOUNDS="$out/sounds" "$slug" tests/all.slug

printf '\001\002\003\004\005\006\007\010' | cmp - "$out/frame-2.bin"
echo '1 play beep' | diff - "$out/sounds"
