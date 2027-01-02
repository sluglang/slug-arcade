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

`add` changes the blend mode, and each change ends the batch of drawing sent to
the GPU. A few changes a frame cost little; hundreds, as from a glow drawn
under each of many sprites, can cost most of a frame. Draw in passes, all of
one kind together: every glow, then every sprite.

Textures come from a PNG (`texture(asset("ship.png"))`), from RGBA bytes
(`pixels`), or from rows of text (`picture`). `draw` places one by its centre,
with a `Pose`: `angle`, `scale`, `scaleX`, `scaleY`, `flipX`, `flipY`, `from`
(part of a sprite sheet), `tint`, `alpha` and `add`. `scaleX` and `scaleY`
stretch one axis, and each replaces `scale` on its own axis. Load textures
once, not in the loop.

`target` makes an empty texture and `into` draws into it, for layers and
effects. `camera` draws a scene around a point, to scroll, zoom, turn or shake.

## Canvases

A game that renders in software, as a first-person view or terrain that wears
away, writes thousands of small pieces a frame, which as draws of their own
cost more than their pixels. `canvas` makes a texture that keeps its pixels,
and `pngCanvas` one that holds a PNG's picture. Write them, then `draw` the
canvas once.

`fill` writes a rectangle, without blending, so `alpha` 0 clears it. `copy`
puts another canvas, or a part of it, with its top left where asked, skipping
texels with alpha 0: a stamp, a decal or debris landing. `replace` takes every
pixel as bytes. `column` draws a textured column from another
canvas, `source`: from column `u`, starting at row `v` at `top` and moving
`step` rows a pixel down. A wall of height `h` showing `rows` rows has `step`
`rows / h`; `step` 0 is one flat colour. `repeat`, on by default, wraps `u` and
`v` round the source, and texels with alpha 0 are skipped, so a sprite is
columns too.

```slug ignore
val wall = arcade.canvas(64, 64, asset("wall.rgba"))
val screen = arcade.canvas(320, 200)
arcade.fill(screen, 0, 0, 320, 200, 0x000000)
arcade.column(screen, wall, 10, 40, 160, 1, 12, 0, 64 / 120)
arcade.draw(screen, 400, 300, {scale: 2})
```

`columns` draws many columns in one call, for a game that has thousands of
short ones a frame. Each is one pixel wide, and samples a part of one `source`
canvas, so copy a game's textures into one. It gains only when the records are
packed in forks: packing them on the main task can cost as much as the calls it
saves. It takes a 28-byte record each, all numbers big-endian:

| Bytes | Field |
| --- | --- |
| 2 | `x`, the column of the canvas drawn |
| 8 | `fromX`, `fromY`, `width`, `height`: the part of `source`, 2 each |
| 3 | `red`, `green`, `blue`: the tint, 255 each for none |
| 1 | flags: 1 to repeat `u` and `v` round the part, 0 not to |
| 4 | `top` and `bottom`, rows of the canvas, 2 each |
| 2 | `u`, the column within the part |
| 8 | `v` and `step`, signed, in 65536ths of a row, 4 each |

`u`, `v` and `step` mean what they do for `column`. `x`, `top`, `bottom` and
`u` are whole pixels, and none is negative. For a column whose exact top is
`t`, drawn from the whole row `top`, add `(top - t) * step` to `v`.

With Slug 0.15.0 or later a bytes template writes a record. Earlier versions
append its bytes one at a time with `:+`.

```slug ignore
// `v` and `step` are in 65536ths: int(rows * 65536).
0x"${x:u16be}${fromX:u16be}${fromY:u16be}${width:u16be}${height:u16be}${tint:u24be}${1:u8}${top:u16be}${bottom:u16be}${u:u16be}${v:i32be}${step:i32be}"
```
 A record that names a part outside
`source`, a `step` of more than 4096 rows or other flags, or bytes that are not
whole records, fail the call, and nothing is drawn.

A pixel is written when its centre is inside what a call names, and what falls
outside the canvas is left. Only a canvas can be the `source`; a texture from
`texture` or `pixels` keeps no pixels. `read` returns a canvas's pixels and
`pixelAt` one of them, as `0xRRGGBBAA`, or 0 outside. A canvas changed and
drawn again in the same frame shows each as it was when drawn, which costs an
upload each time: write it all, then draw it.

`mouse` returns `[x, y]`; the buttons are keys named `mouse-left`,
`mouse-right` and `mouse-middle`.

## Sound

`sound` (8-bit samples) and `wav` (a WAV file) define named sounds. `effect`
plays one over itself, with `volume` and `pitch`; `play`, `loop` and `stop`
control the sound's single main copy, and `loop` takes `volume` and `pitch`
too.

## Testing

Headless runs, described below, draw nothing and need no window. On a colour
display they record each call, one a line: `drawn()` returns the frame's calls
so far, `dump <frame>` writes them to `frame-<n>.txt`, and RECORD and HASHES
take them in place of bits. The screen has no pixels, so `shot` and
`screenshot` are refused. A canvas has its own: `read` and `pixelAt` work, a
canvas drawn is recorded with a checksum of what it held, and in a frame the
script dumps it is also written to `frame-<n>-texture-<id>.png`, where `<id>`
is the number the record gives it. Each frame has exactly one update. A script line may also move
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
that the next `frame` call completes. A `loop` with its own volume or pitch
has them after the name.

Failures throw `Error` values whose `type` is `native.arcade`.

## Reference

A parameter with `= value` may be left out.

```text
keys: list<str>
open = fn(title:str, width:num, height:num, options:Options = {}):nil
overlay = fn(x:num, y:num, width:num, height:num, rgb:num):nil
present = fn(bits:bytes):nil
frame = fn():bool
down = fn(key:str):bool
pressed = fn(key:str):bool
frameCount = fn():num
screenshot = fn(path:str, scale = 2):nil
sound = fn(name:str, samples:bytes, rate = 22050):nil
play = fn(name:str):nil
loop = fn(name:str, mix:Mix = {}):nil
stop = fn(name:str):nil
close = fn():nil
run = fn<S>(config:Config, load:fn():S, update:fn(S):S|nil, draw:fn(S):any|nil):nil
clear = fn(colour = 0):nil
rect = fn(x:num, y:num, width:num, height:num, colour:num, style:Style = {}):nil
line = fn(x1:num, y1:num, x2:num, y2:num, colour:num, style:Style = {}):nil
circle = fn(x:num, y:num, radius:num, colour:num, style:Style = {}):nil
triangle = fn(x1:num, y1:num, x2:num, y2:num, x3:num, y3:num, colour:num, style:Style = {}):nil
text = fn(x:num, y:num, message:str, colour:num, scale = 1, style:Style = {}):nil
textWidth = fn(message:str, scale = 1):num
texture = fn(data:bytes, smooth = false):Texture
pixels = fn(width:num, height:num, rgba:bytes, smooth = false):Texture
target = fn(width:num, height:num, smooth = false):Texture
picture = fn(rows:list<str>, colours:map<str, num>):Texture
width = fn(picture:Texture):num
height = fn(picture:Texture):num
draw = fn(picture:Texture, x:num, y:num, pose:Pose = {}):nil
into = fn(picture:Texture, body:fn():any|nil):nil
camera = fn(view:View, body:fn():any|nil):nil
mouse = fn():list<num>
canvas = fn(width:num, height:num, rgba:bytes|nil = nil, smooth = false):Texture
pngCanvas = fn(data:bytes, smooth = false):Texture
copy = fn(picture:Texture, source:Texture, x:num, y:num, from:list<num>|nil = nil):nil
replace = fn(picture:Texture, rgba:bytes):nil
fill = fn(picture:Texture, x:num, y:num, width:num, height:num, colour:num, alpha = 255):nil
column = fn(picture:Texture, source:Texture, x:num, top:num, bottom:num, width:num, u:num, v:num, step:num, repeat = true, tint = 0xffffff):nil
columns = fn(picture:Texture, source:Texture, records:bytes):nil
read = fn(picture:Texture):bytes
pixelAt = fn(picture:Texture, x:num, y:num):num
drawn = fn():str
wav = fn(name:str, data:bytes):nil
effect = fn(name:str, mix:Mix = {}):nil

resource Texture
type Options = {rotate: bool|nil, scale: num|nil, colour: bool|nil}
type Config = {width: num, height: num, title: str|nil, scale: num|nil}
type Style = {alpha: num|nil, add: bool|nil, fill: bool|nil, thickness: num|nil}
type View = {x: num, y: num, zoom: num|nil, angle: num|nil}
type Pose = {angle: num|nil, scale: num|nil, scaleX: num|nil, scaleY: num|nil,
             flipX: bool|nil, flipY: bool|nil, from: list<num>|nil,
             tint: num|nil, alpha: num|nil, add: bool|nil}
type Mix = {volume: num|nil, pitch: num|nil}
```
