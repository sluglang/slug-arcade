# Design: a canvas, a picture the game writes with large operations

Status: proposed, 2026-12-31. Nothing here is built.

## Why

A game that renders in software, such as a first-person view with textured
walls and floors, draws thousands of small pieces a frame. Each is a call from
Slug, and the calls cost more than the pixels. Slug's values are immutable, so a
game cannot keep a frame buffer of its own and change it.

A canvas is a pixel buffer held by Arcade. Slug holds a handle to it and says
what to do in large steps: a wall column, a floor column, a rectangle. Arcade
does the pixels in C and puts the canvas on screen as one texture. Slug values
stay immutable; the canvas is a resource, as a target or an open file is.

## What we measured

A first-person game (a Doom-style level viewer) on one Apple silicon Mac, Slug
0.13.2, Arcade 0.13.0, with its columns traced in four forks. "2 px" and "4 px"
are the widths of its columns. On screen, standing at one spawn point, median
time in the draw callback, three runs:

| Version | 2 px | 2 px frames a second | 4 px |
| --- | --- | --- | --- |
| The game as it is | 20.9 ms | 45 | 11.0 ms |
| One call per floor column, 2 bytes a cell | 17.4 ms | 52 | 9.4 ms |

Headless, without the record, to see how much is left to save:

| Version | 2 px | 4 px |
| --- | --- | --- |
| The game as it is | 17.5 ms | 9.4 ms |
| One call per floor column, 2 bytes a cell | 14.0 ms | 7.7 ms |
| No drawing at all | 8.9 ms | 5.2 ms |

The last row is what tracing, waiting for the forks and the rest of the game
cost, and no drawing design goes below it. On screen the first two versions ran
about 3.4 ms slower than headless. So a canvas has room to bring 2 px under the
16.7 ms that 60 frames a second needs, if drawing into it and uploading it cost
a few milliseconds. **Neither has been measured.**

Tried and set aside, with throwaway prototypes:

- **A batch call, 16 bytes a piece** (any part of a texture anywhere): 21.8 ms
  with pieces packed on the main task, which is worse than no batch. Packing
  bytes in Slug costs about what drawing does. Packed in the forks, 18.5 ms.
- **A stacked wall column, 6 bytes a piece:** 17.3 ms against 17.5 ms without
  it, which is noise.
- **A floor column in C, given the view:** 17.1 ms, on earlier code. Good, but a
  call for one kind of game; the canvas takes it in as `floor`.
- **Native code in the game:** it cannot draw. A handle belongs to the module
  that made it, and a second library has its own raylib with no window.
- **Only replacing a texture's pixels:** useful, and part of this design, but on
  its own the game would still have to make the pixels somewhere.

## The canvas

A canvas is a `Texture` that also has its pixels in memory, as a `target` is a
`Texture` that can be drawn into. `draw`, `width` and `height` work on it
unchanged. The operations below fail on a texture that is not a canvas, and
`into` fails on a canvas.

```slug ignore
/** A canvas, transparent, or holding `rgba` as `pixels` takes it. */
export val canvas = fn(width:num, height:num, rgba:bytes|nil = nil, smooth = false):Texture

/** A canvas holding a PNG file's picture. */
export val pngCanvas = fn(data:bytes, smooth = false):Texture

/** Replaces every pixel. */
export val replace = fn(picture:Texture, rgba:bytes):nil

export val fill = fn(picture:Texture, x:num, y:num, width:num, height:num, colour:num, alpha = 255):nil

/** Copies `source`, or its part `from`, with its top left at (`x`, `y`). */
export val copy = fn(picture:Texture, source:Texture, x:num, y:num, from:list<num>|nil = nil):nil

/**
 * A textured column, `width` pixels wide, from `top` to `bottom`. It samples
 * `source` at column `u`, starting at row `v` and moving `step` rows a pixel.
 */
export val column = fn(picture:Texture, source:Texture, x:num, top:num, bottom:num, width:num,
    u:num, v:num, step:num, repeat:bool = true, tint:num = 0xffffff):nil

/**
 * A column of a flat floor or ceiling seen in perspective. For each row, the
 * distance is `rise / (row - horizon)`, and `source` is sampled at
 * (`atX + distance * rayX`, `atY + distance * rayY`), repeating.
 */
export val floor = fn(picture:Texture, source:Texture, x:num, top:num, bottom:num, width:num,
    atX:num, atY:num, rayX:num, rayY:num, rise:num, horizon:num, tint:num = 0xffffff):nil

/** The canvas's pixels, four bytes each. */
export val read = fn(picture:Texture):bytes

/** One pixel, as `0xRRGGBBAA`. */
export val pixelAt = fn(picture:Texture, x:num, y:num):num
```

The rules for all of them:

- Coordinates are canvas pixels. A pixel is covered when its centre is inside.
- Drawing is clipped to the canvas; nothing outside it is an error.
- A source pixel with alpha 0 is skipped, and any other is written as it is.
  There is no blending in the first version.
- `tint` multiplies the source's colour, as in `draw`.
- A source must be a canvas, and must not be the canvas written. Arcade keeps
  no pixels for other textures.
- `floor` takes 13 of the 16 argument cells a native function may have.

There is no call that sets one pixel. A game that needs that many small writes
builds `rgba` and calls `replace`.

A canvas need not be the window's size. One 400 pixels wide, drawn with
`scaleX: 2`, gives the 2 px look with half the pixels to fill.

## Upload

A changed canvas is uploaded when it is next drawn. raylib holds draws in a
batch, so a canvas drawn, changed and drawn again in one frame must flush the
batch before the upload, or both draws show the later pixels. The prototype has
to show that this works.

## Who writes

All of this runs on the main task. Arcade declares no function thread-safe, so a
fork that calls one fails, and spawned tasks take turns on one thread, so two
never write at once. Forks compute what to draw and return plain values.

We had said only the task that made a canvas may write it. Arcade cannot tell
which task calls it. The proposal is to rely on the two rules above and add no
check. **This is a change, and needs agreement.**

## Headless runs

A canvas has its pixels with or without a window, so tests can see what today's
frame record cannot:

- drawing a canvas records its usual line with a checksum of its pixels;
- a `dump` also writes each canvas drawn in that frame as a PNG;
- `read` and `pixelAt` work in a test.

Pixels must match across platforms. `column` steps in fixed point. `floor` needs
division, so `game.c` must be compiled without floating-point contraction, and
CI must compare checksums across the three platforms. Whether the manifest can
ask for that compiler flag is to be checked.

## Two games

**The first-person viewer.** It traces in forks as now. On the main task each
wall piece is one `column`, without the loop that tiles a texture down a wall;
each floor or ceiling piece is one `floor`, with no sampling in Slug; sprites
are `column` calls, whose transparent pixels are skipped. The canvas is then
drawn once, and the heads-up display over it as now.

**Destructible terrain.** The land is a canvas. An explosion is a `fill` with
alpha 0, debris landing is a `copy`, and `pixelAt` says whether a shot hit
ground. It uses neither `column` nor `floor`.

`column` is for games that scale strips: first-person views, and racing games
with scaled scenery. `floor` is for those with a ground seen in perspective,
including a Mode 7 style track. Other games need only `canvas`, `replace`,
`fill`, `copy` and `pixelAt`.

## Order of work

1. A prototype of `canvas`, `column` and `floor` with the viewer, measured on
   screen. **Go on only if 2 px is clearly better than 17.4 ms**, and ideally
   holds 60 frames a second.
2. `canvas`, `replace`, `read`, `pixelAt`, the headless record, and tests.
3. `fill` and `copy`.
4. `column` and `floor`, with the cross-platform checksum tests.

If step 1 fails, steps 2 and 3 are still worth having on their own, for games
that make or change pictures.

## Left for later

- Blending, and `add`.
- A palette, with one byte a pixel.
- Rotated or scaled `copy`.
- A filled floor region in one call, if one call per column piece proves too
  many.
- A buffer that another library can write, which the native interface has no way
  to express.
