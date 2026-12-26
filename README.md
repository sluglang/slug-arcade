# slug-arcade

A 1-bit arcade display, keyboard input, sound, and a 60 Hz frame clock for
[Slug](https://github.com/sluglang/slug-rs), on macOS and Linux. The clutch is
in [`clutch/slug-arcade.clutch`](clutch/slug-arcade.clutch), and its
[documentation](clutch/slug-arcade.clutch/docs/README.md) describes the module.

It needs Slug 0.11.2 or later and a C compiler. On Linux it also needs the X11
and OpenGL development packages (on Debian and Ubuntu: `libx11-dev
libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxext-dev libgl-dev`).

```sh
slug stage clutch/slug-arcade.clutch         # build the native library
slug .                                       # move a square with the arrows
sh scripts/test.sh                           # headless checks
mkdir -p dist && slug pack clutch/slug-arcade.clutch dist   # make an archive
```

Packing needs a library for each platform the manifest lists (Linux and macOS,
on x86_64 and arm64), so stage on each and gather them before `slug pack`.

raylib is vendored; see [VENDOR.md](clutch/slug-arcade.clutch/native/vendor/VENDOR.md).
