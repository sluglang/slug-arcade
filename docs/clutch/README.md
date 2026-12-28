# slug-arcade

A 2D game library on [raylib](https://www.raylib.com): a colour display,
textures, a camera, keyboard, mouse, sound, and a 60 Hz game loop, on macOS,
Linux and Windows. It also has a 1-bit arcade display.

[Source](https://github.com/sluglang/slug-arcade/blob/master/src/slug/arcade.slug).

## A game

`run` opens a colour display and drives the loop. `load` returns the first
state, `update` makes the next one 60 times a second, and `draw` draws it.

```text
val arcade = import("slug.arcade")

val main = fn() {
    arcade.run(
        {width: 640, height: 360},
        fn() { {x: 320} },
        fn(state) {
            if (arcade.pressed("escape")) {
                nil
            } else if (arcade.down("left")) {
                state + {x: state.x - 4}
            } else {
                state
            }
        },
        fn(state) {
            arcade.clear(0x101828)
            arcade.circle(state.x, 180, 12, 0xffcc00)
        },
    )
}
```

The type of the state comes from `load`. A game of any size names it, and
its callbacks, written as named functions, say so:

```text
type State = {x: num, speed: num}

val load = fn() { {x: 320, speed: 4} }

val update = fn(state:State):State|nil {
    if (arcade.pressed("escape")) { nil } else { state + {x: state.x + state.speed} }
}

val draw = fn(state:State) {
    arcade.clear(0x101828)
    arcade.circle(state.x, 180, 12, 0xffcc00)
}

val main = fn() {
    arcade.run({width: 640, height: 360}, load, update, draw)
}
```

`update` returning nil ends the game, as does closing the window.

A program with its own loop calls `open` with `{colour: true}`, then draws and
calls `frame`.

## Drawing

Colours are `0xRRGGBB`. The picture stays from frame to frame, so most games
`clear` it first. Shapes are `rect`, `line`, `circle` and `triangle`; `text`
writes in a 10-pixel font, at any whole scale. A `Style` sets `alpha`, `add`
(add light, for glows), `fill` and a line's `thickness`.

Textures come from a PNG (`texture(asset("ship.png"))`), from RGBA bytes
(`pixels`), or from rows of text (`picture`). `draw` places one by its centre,
with a `Pose`: `angle`, `scale`, `flipX`, `flipY`, `from` (part of a sprite
sheet), `tint`, `alpha` and `add`. Load textures once, not in the loop.

`target` makes an empty texture and `into` draws into it, for layers and
effects. `camera` draws a scene around a point, to scroll, zoom, turn or shake.

`mouse` returns `[x, y]`; the buttons are keys named `mouse-left`,
`mouse-right` and `mouse-middle`.

## Sound

`sound` (8-bit samples) and `wav` (a WAV file) define named sounds. `effect`
plays one over itself, with `volume` and `pitch`; `play`, `loop` and `stop`
control the sound's single main copy.

## Testing

Headless runs, described below, draw nothing and need no window. On a colour
display they record each call, one a line: `drawn()` returns the frame's calls
so far, `dump <frame>` writes them to `frame-<n>.txt`, and RECORD and HASHES
take them in place of bits. There are no pixels, so `shot` and `screenshot`
are refused. Each frame has exactly one update. A script line may also move
the mouse, as `mouse:40,50`, where it stays until moved again.

## The 1-bit display

A program opens the display once, then repeats: read input, update its
state, `present` a frame of bits, and call `frame`, which shows the frame
and waits for the next 60 Hz tick. `frame` returns false when the player
closes the window (or presses Escape), and the program should then `close`.

A frame is `height` rows of `width` bits, each row `width / 8` bytes, with
the least significant bit of a byte leftmost. With `rotate: true` the frame
is shown turned 90 degrees counter-clockwise, as on an upright arcade
monitor: bit `u` of row `v` appears at column `v`, line `width - 1 - u`.

Headless mode. When the environment variable SLUG_ARCADE_HEADLESS names an
input script, no window opens, frames do not wait, and input comes from the
script. Each script line is one of:

    <frame> <key>...   from this frame on, exactly these keys are held
                       (`-` or no keys means none)
    end <frame>        `frame` returns false once this many frames are done
    dump <frame>       write that frame's bits to $SLUG_ARCADE_OUT/frame-<n>.bin
    shot <frame>       write that frame as PNG to $SLUG_ARCADE_OUT/frame-<n>.png

Frames are numbered from 0; the frame that a `frame` call completes is the
number `frameCount` returned before the call. Input lines must be in frame
order, `#` starts a comment, and SLUG_ARCADE_OUT defaults to the current
directory. SLUG_ARCADE_HEADLESS set to `-` means no input, and the run
then ends after 600 frames. When SLUG_ARCADE_RECORD names a file, every
frame's bits are appended to it; when SLUG_ARCADE_HASHES does, each
frame's 64-bit FNV-1a hash is appended, as 8 little-endian bytes.

For the 1-bit display, `sound` defines a named sound from 8-bit unsigned mono samples (128
is silence); `play` starts it from the beginning, `loop` plays it over and
over, and `stop` stops it. Headless runs make no sound; when
SLUG_ARCADE_SOUNDS names a file, each `play`, `loop`, and `stop` call is
written to it as a line `<frame> <play|loop|stop> <name>`, with the frame
that the next `frame` call completes.

Failures throw `Error` values whose `type` is `native.arcade`.
