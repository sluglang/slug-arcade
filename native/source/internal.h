/* What arcade.c and game.c share. Not part of the clutch's interface. */
#ifndef SLUG_ARCADE_INTERNAL_H
#define SLUG_ARCADE_INTERNAL_H

#include <stdio.h>

#include "native/source/slug_arcade.h"
#include "native/vendor/raylib/src/raylib.h"

#define MAX_OVERLAYS 16
#define MAX_KEYS 8
#define MAX_EVENTS 65536
#define MAX_SOUNDS 32
#define MAX_SOUND_NAME 32
/* Without an input script, a headless run ends after this many frames. */
#define UNSCRIPTED_FRAMES 600
/* Codes for the mouse buttons, after every key's. */
#define MOUSE_CODE 500
#define MAX_ALIASES 4

/* The length of a frame, in seconds. */
#define TICK (1.0 / 60.0)

typedef struct {
    int32_t x, y, width, height;
    Color color;
} overlay;

/* A named sound. `loaded` is set once raylib holds its samples. */
typedef struct {
    char name[MAX_SOUND_NAME];
    Sound sound;
    bool loaded;
    bool looping;
    /* Copies that let `effect` overlap a sound with itself. */
    Sound aliases[MAX_ALIASES];
    int alias_count, next_alias;
} named_sound;

/* One script line: from `frame` on, `keys` are held (headless mode). */
typedef struct {
    int64_t frame;
    int key_count;
    int keys[MAX_KEYS];
    bool moves_mouse;
    int32_t mouse_x, mouse_y;
} input_event;

/* A `dump` or `shot` script line. */
typedef struct {
    int64_t frame;
    bool png;
} capture;

typedef struct {
    bool open;
    bool headless;
    /* A colour display, drawn by game.c, rather than a 1-bit one. */
    bool colour;
    int32_t mouse_x, mouse_y;
    int32_t width, height, rotate, scale;
    int32_t shown_width, shown_height;
    uint8_t *bits;
    size_t bits_length;
    Color *pixels;
    Texture2D texture;
    overlay overlays[MAX_OVERLAYS];
    int overlay_count;
    int64_t frames;
    /* When the current frame started, and how long the one before it took. */
    double started, took;
    /* Headless input and captures. */
    input_event events[MAX_EVENTS];
    int event_count;
    capture captures[MAX_EVENTS];
    int capture_count;
    int64_t end_frame;
    const char *out_dir;
    FILE *record;
    FILE *hashes;
    FILE *sound_log;
    bool audio;
    named_sound sounds[MAX_SOUNDS];
    int sound_count;
    bool held[512];
    bool previous[512];
} arcade_state;

extern arcade_state arcade;

/* In arcade.c: the headless files and input script, and what both kinds of
 * display do alike. */
int32_t slug_arcade_headless_open(const char *script);
void slug_arcade_apply_script(void);
void slug_arcade_loop_sounds(void);

/* In game.c. */
bool slug_game_frame(void);
void slug_game_show(void);
void slug_game_close(void);
bool slug_game_pressed(int code);

#endif
