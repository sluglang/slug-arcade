# slug-arcade

A 2D game library on raylib for [Slug](https://github.com/sluglang/slug-rs),
on macOS, Linux and Windows: a colour display, textures, a camera, keyboard,
mouse, sound and a 60 Hz game loop, and a 1-bit arcade display. The module is
[`src/slug/arcade.slug`](src/slug/arcade.slug), and its
[documentation](docs/clutch/README.md) describes it.

It needs Slug 0.12.0 or later and a C compiler. Windows needs
LLVM (`clang` and `llvm-ar`) and Git, whose `sh` runs the build script; CI
builds it and runs the headless checks there, and its window, keyboard and sound
have not yet been tried on a real machine. On Linux it also needs the X11
and OpenGL development packages (on Debian and Ubuntu: `libx11-dev
libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxext-dev libgl-dev`).

```sh
slug stage .                                 # build the native library
slug .                                       # fly the demo ship
sh scripts/test.sh                           # headless checks
mkdir -p dist && slug pack . dist   # make an archive
```

Packing needs a library for each platform the manifest lists (Linux on x86_64
and arm64, macOS on Apple silicon and Windows on x86_64, the platforms Slug is
released for), so stage on each and gather them before `slug pack`.

To release, set `version` in `project.toml`, rename `## Unreleased` in
`changelog.md` to `## <version> (<date>)` with a fresh `## Unreleased` above it,
merge that, then tag the merge commit `v<version>` and push the tag. CI drafts
a release with that changelog section as its notes; review it and publish it.

raylib is vendored; see [VENDOR.md](native/vendor/VENDOR.md).
