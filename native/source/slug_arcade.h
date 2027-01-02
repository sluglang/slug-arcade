#ifndef SLUG_ARCADE_H
#define SLUG_ARCADE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* slug_arcade_open, present, and screenshot status values. */
#define SLUG_ARCADE_OK 0
#define SLUG_ARCADE_ALREADY_OPEN 1
#define SLUG_ARCADE_BAD_SIZE 2
#define SLUG_ARCADE_BAD_SCRIPT 3
#define SLUG_ARCADE_NOT_OPEN 4
#define SLUG_ARCADE_WRITE_FAILED 5
#define SLUG_ARCADE_NO_WINDOW 6
#define SLUG_ARCADE_UNKNOWN_SOUND 7
/* A colour call on a 1-bit display, or a 1-bit call on a colour one. */
#define SLUG_ARCADE_WRONG_MODE 8
#define SLUG_ARCADE_BAD_IMAGE 9
#define SLUG_ARCADE_NEEDS_WINDOW 10
/* A target or camera begun inside one, or one ended that was not begun. */
#define SLUG_ARCADE_NESTED 11
/* A texture from a display that has since been closed, or too many. */
#define SLUG_ARCADE_BAD_TEXTURE 12
#define SLUG_ARCADE_BAD_SOUND 13
/* A canvas call on a texture that is not a canvas. */
#define SLUG_ARCADE_NOT_CANVAS 14

/* Opens the display for 1-bit frames of `width` by `height` pixels. With
 * `rotate` 1 a frame is shown turned 90 degrees counter-clockwise, as on an
 * upright arcade monitor. When SLUG_ARCADE_HEADLESS is set no window opens and
 * input comes from the script it names. */
int32_t slug_arcade_open(const char *title, int32_t width, int32_t height, int32_t rotate,
                         int32_t scale);

/* Colours lit pixels inside a rectangle of the displayed (rotated) frame.
 * Later rectangles take precedence. Unlit pixels are black and lit pixels
 * outside every rectangle are white. */
int32_t slug_arcade_overlay(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rgb);

/* Copies the next frame: rows of `width` bits, least significant bit first. */
int32_t slug_arcade_present(const uint8_t *bits, size_t length);

/* Shows the presented frame, waits for the next 60 Hz tick, and reads input.
 * Returns false when the window closes or the headless script ends. */
void slug_arcade_show(void);
void slug_arcade_wait(void);
bool slug_arcade_frame(void);

/* Whether a named key is held, or went down since the previous frame. */
bool slug_arcade_down(const char *key);
bool slug_arcade_pressed(const char *key);

/* The number of completed frames. */
int64_t slug_arcade_frame_count(void);

/* Writes the presented frame, as displayed and enlarged by `scale`, as PNG. */
int32_t slug_arcade_screenshot(const char *path, int32_t scale);

/* Defines (or redefines) a named sound from 8-bit unsigned mono samples at
 * `rate` samples a second. Up to 32 sounds; names are under 32 bytes. */
int32_t slug_arcade_sound(const char *name, const uint8_t *samples, size_t length,
                          int32_t rate);

/* Plays a sound once from its start (`mode` 0), plays it repeatedly (1), or
 * stops it (2). Headless runs log each call to SLUG_ARCADE_SOUNDS. */
int32_t slug_arcade_play(const char *name, int32_t mode);

/* Plays a sound repeatedly at `volume`, 0 to 1, and `pitch`, 0.1 to 10,
 * starting it again if it is already looping. */
int32_t slug_arcade_loop(const char *name, double volume, double pitch);

/* Sounds from a WAV file, and one that may overlap itself. `volume` is 0 to
 * 1 and `pitch` 0.1 to 10. */
int32_t slug_arcade_wav(const char *name, const uint8_t *data, size_t length);
int32_t slug_arcade_effect(const char *name, double volume, double pitch);

/* The colour display, up to 4096 pixels a side. Drawing goes to an offscreen
 * picture that each frame shows, `scale` times over; it stays until drawn
 * over. Colours are 0xRRGGBB, `alpha` is 0 to 255, and `add` adds light
 * rather than mixing. A headless run draws nothing on the screen, and records
 * each call. */
typedef struct slug_game_texture slug_game_texture;

int32_t slug_game_open(const char *title, int32_t width, int32_t height, int32_t scale);
/* Whether an update is due, at 60 a second; when it is, what `pressed`
 * reports is what was pressed since the last. A headless run has one a frame. */
bool slug_game_tick(void);

int32_t slug_game_clear(uint32_t rgb);
int32_t slug_game_rect(double x, double y, double width, double height, uint32_t rgb,
                       int32_t alpha, bool add, bool fill);
int32_t slug_game_line(double x1, double y1, double x2, double y2, double thickness,
                       uint32_t rgb, int32_t alpha, bool add);
int32_t slug_game_circle(double x, double y, double radius, uint32_t rgb, int32_t alpha,
                         bool add, bool fill);
int32_t slug_game_triangle(double x1, double y1, double x2, double y2, double x3, double y3,
                           uint32_t rgb, int32_t alpha, bool add, bool fill);
int32_t slug_game_text(double x, double y, const char *text, int32_t scale, uint32_t rgb,
                       int32_t alpha, bool add);
int64_t slug_game_text_width(const char *text, int32_t scale);

/* Textures: from a PNG file, from rows of RGBA pixels, or empty to draw
 * into. `smooth` filters one that is scaled or turned. */
int32_t slug_game_png(const uint8_t *data, size_t length, bool smooth, slug_game_texture **out);
int32_t slug_game_pixels(int32_t width, int32_t height, const uint8_t *rgba, size_t length,
                         bool smooth, slug_game_texture **out);
int32_t slug_game_target(int32_t width, int32_t height, bool smooth, slug_game_texture **out);
int64_t slug_game_width(slug_game_texture *texture);
int64_t slug_game_height(slug_game_texture *texture);
void slug_game_release(slug_game_texture *texture);
/* The part of a texture at (`from_x`, `from_y`), all of it when `width` and
 * `height` are 0, centred on (`x`, `y`), turned `angle` degrees clockwise and
 * scaled; a negative scale mirrors. */
int32_t slug_game_draw(slug_game_texture *texture, double x, double y, double angle,
                       double scale_x, double scale_y, int32_t from_x, int32_t from_y,
                       int32_t width, int32_t height, uint32_t tint, int32_t alpha, bool add);

/* A canvas is a texture that keeps its pixels, four bytes each: red, green,
 * blue, alpha. It is drawn like any texture, and written with the calls below,
 * which cover the pixels whose centres are inside what they name. */
int32_t slug_game_canvas(int32_t width, int32_t height, const uint8_t *rgba, size_t length,
                         bool filled, bool smooth, slug_game_texture **out);
int32_t slug_game_png_canvas(const uint8_t *data, size_t length, bool smooth,
                             slug_game_texture **out);
/* The part of another canvas at (`from_x`, `from_y`), all of it when `width`
 * and `height` are 0, with its top left at (`x`, `y`). Texels with alpha 0 are
 * skipped. */
int32_t slug_game_copy(slug_game_texture *canvas, slug_game_texture *source, double x, double y,
                       int32_t from_x, int32_t from_y, int32_t width, int32_t height);
int32_t slug_game_replace(slug_game_texture *canvas, const uint8_t *rgba, size_t length);
int32_t slug_game_fill(slug_game_texture *canvas, double x, double y, double width, double height,
                       uint32_t rgb, int32_t alpha);
/* Samples another canvas, `source`, at column `u`, from row `v` at `top`,
 * `step` rows a pixel down. Texels with alpha 0 are skipped. */
int32_t slug_game_column(slug_game_texture *canvas, slug_game_texture *source, double x,
                         double top, double bottom, double width, double u, double v, double step,
                         bool repeat, uint32_t tint);
/* Draws a column, one pixel wide, for each packed record, from parts of
 * `source`. */
int32_t slug_game_columns(slug_game_texture *canvas, slug_game_texture *source,
                          const uint8_t *records, size_t length);
int32_t slug_game_read(slug_game_texture *canvas, const uint8_t **data, size_t *length);
/* `pixel` is 0xRRGGBBAA, or 0 outside the canvas. */
int32_t slug_game_pixel_at(slug_game_texture *canvas, double x, double y, int64_t *pixel);

/* Draws into a target until `slug_game_screen`. */
int32_t slug_game_into(slug_game_texture *target);
int32_t slug_game_screen(void);
/* Puts (`x`, `y`) at the middle of the picture until `slug_game_camera_end`. */
int32_t slug_game_camera(double x, double y, double zoom, double angle);
int32_t slug_game_camera_end(void);

double slug_game_mouse_x(void);
double slug_game_mouse_y(void);
/* This frame's calls so far, in a headless run; empty in a window. */
const char *slug_game_drawn(void);
int32_t slug_game_screenshot(const char *path, int32_t scale);

/* Closes the display. Closing twice is harmless. */
void slug_arcade_close(void);

#endif
