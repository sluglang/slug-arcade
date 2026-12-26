# Vendored raylib

`raylib/` is raylib 6.2 (https://github.com/raysan5/raylib, tag `6.2`,
release tarball SHA-256
`df7a13129b1bec9e73a6962efff170beba310ee6eab8f94cd000b7316b4db5ee`), under
its zlib license in `raylib/LICENSE`. GLFW, under `raylib/src/external/glfw`,
keeps its own zlib license.

Only what `slug.arcade` builds is kept: `src/` without `rmodels.c`, the
platforms other than `rcore_desktop_glfw.c`, the external headers for
unused file formats, and GLFW's `deps/glad`, `getopt`, and Wayland
protocols. `build-raylib.sh` compiles `rcore`, `rshapes`, `rtextures`,
`rtext`, `raudio`, and `rglfw` into a static library; it does not
use raylib's Makefile.

`src/config.h` disables the features whose sources were removed, by setting
their default to 0. Each change is marked `// slug: disabled`.

To update: unpack a new release, copy the same files, reapply the
`config.h` changes, and rebuild with `slug stage .`.
