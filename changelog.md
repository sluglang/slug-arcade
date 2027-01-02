# Changelog

## Unreleased

## 0.15.0 (2027-01-01)

- `columns` draws many one-pixel columns of a canvas in one call, from packed
  records that each sample a part of one source canvas. In a first-person view
  at one-pixel columns, with the records packed in forks, it cut the main
  task's drawing from 15 ms to 3 ms a frame.
- Slug 0.13.2 or later is needed, as before.

## 0.14.0 (2026-12-31)

- A canvas, a texture that keeps its pixels, for games that render in
  software: `canvas`, `pngCanvas`, `column`, `fill`, `copy`, `replace`,
  `read` and `pixelAt`. A headless run records a checksum of each canvas
  drawn, and a dumped frame writes it as a PNG.
- Slug 0.13.2 or later is needed, as before.

## 0.13.0 (2026-12-30)

- A profile counts the wait for the next frame as idle, apart from the
  drawing. Slug 0.13.2 or later is needed.
- The guide lists `scaleX` and `scaleY` among the `Pose` fields.

## 0.12.1 (2026-12-29)

- `loop` takes the same `Mix` as `effect`, its volume and pitch.
- The guide lists every signature, and says what changing the blend mode costs.
- Built with Slug and `slug-core` 0.12.0. Slug 0.12.0 or later is needed.
- The guide shows a game whose state has a named type.

## 0.12.0 (2026-12-27)

The first release from this repository.

- Moved `slug-arcade` here from slug-rs, with its history. It is a project with
  its native code at the root.
- Added a 2D game library: `run`, a colour display, textures and render
  targets, a camera, shapes, text, mouse input, WAV sounds and overlapping
  effects, and a headless record of draw calls. The 1-bit calls are unchanged.
- Added Windows on x86_64. It builds and passes the headless tests; a window has
  not yet been opened on a Windows machine.
- raylib is now 6.2 (from 5.5). The module is unchanged.
- Built for Linux on x86_64 and arm64 and for macOS on Apple silicon. Intel
  macOS is dropped: Slug has no release for it.
