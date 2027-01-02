/* The colour display: raylib draws on the GPU into an offscreen picture, which
 * each frame shows in the window. A headless run makes no GPU call; it checks
 * the arguments the same way and writes each call down. A canvas's pixels are
 * held and written here, with or without a window. */
#include "native/source/internal.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "native/vendor/raylib/src/rlgl.h"

#define MAX_SIDE 4096
#define MAX_TEXTURES 1024
#define FONT_SIZE 10

/* A texture the GPU holds. A handle's release only marks it, and the frame
 * loop unloads it, where the GPU may be used. */
typedef struct {
    bool used, released, is_target;
    int32_t width, height;
    Texture2D texture;
    RenderTexture2D target;
} slot;

struct slug_game_texture {
    int slot;
    /* The display it was made on, and its number there for the record. */
    uint32_t session, id;
    bool is_target;
    int32_t width, height;
    /* A canvas's own pixels, RGBA, or NULL for a texture that is not one. */
    uint8_t *pixels;
    /* Whether the pixels have changed since they were uploaded, and since
     * their checksum was taken. */
    bool stale, unhashed;
    uint64_t hash;
};

static slot slots[MAX_TEXTURES];
static uint32_t session = 1;

static struct {
    RenderTexture2D screen;
    uint32_t textures; /* Made on this display. */
    uint32_t target;   /* The id of the target being drawn into, or 0. */
    bool camera;
    int blend; /* What the GPU is set to, or -1 for not known. */
    bool ticking, ticked;
    double owed;
    bool latched[512], hit[512];
    char *record;
    size_t length, capacity;
} game;

/* ---- the record of a headless run ---- */

static void record(const char *format, ...) {
    if (!arcade.headless) {
        return;
    }
    va_list arguments;
    va_start(arguments, format);
    int needed = vsnprintf(NULL, 0, format, arguments);
    va_end(arguments);
    if (needed < 0) {
        return;
    }
    size_t wanted = game.length + (size_t)needed + 1;
    if (wanted > game.capacity) {
        size_t capacity = game.capacity == 0 ? 4096 : game.capacity;
        while (capacity < wanted) {
            capacity *= 2;
        }
        char *grown = realloc(game.record, capacity);
        if (grown == NULL) {
            return;
        }
        game.record = grown;
        game.capacity = capacity;
    }
    va_start(arguments, format);
    vsnprintf(game.record + game.length, (size_t)needed + 1, format, arguments);
    va_end(arguments);
    game.length += (size_t)needed;
}

/* Two decimals and no -0, so that every platform writes the same. */
static double tidy(double value) {
    double rounded = round(value * 100.0) / 100.0;
    return rounded == 0 ? 0 : rounded;
}

static void record_look(uint32_t rgb, int32_t alpha, bool add) {
    record(" #%06x", (unsigned)(rgb & 0xffffff));
    if (alpha != 255) {
        record(" alpha=%d", (int)alpha);
    }
    if (add) {
        record(" add");
    }
}

/* ---- checks and state ---- */

static int32_t drawing(void) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    return arcade.colour ? SLUG_ARCADE_OK : SLUG_ARCADE_WRONG_MODE;
}

static bool finite_all(int count, ...) {
    va_list values;
    va_start(values, count);
    bool ok = true;
    for (int i = 0; i < count; i++) {
        double value = va_arg(values, double);
        ok = ok && value > -1e9 && value < 1e9;
    }
    va_end(values);
    return ok;
}

static Color colour(uint32_t rgb, int32_t alpha) {
    int a = alpha < 0 ? 0 : alpha > 255 ? 255 : alpha;
    return (Color){(unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8), (unsigned char)rgb,
                   (unsigned char)a};
}

/* Mixing keeps a picture's own alpha whole, so that a target drawn into with
 * translucent colours is not left with holes; what a target holds is then
 * premultiplied, and drawing one needs the third mode. Changing mode ends a
 * batch, so it is changed only when it differs. */
enum { MIX, ADD, PREMULTIPLIED, PREMULTIPLIED_ADD };

static void blend(int mode) {
    if (game.blend == mode) {
        return;
    }
    int source = mode == MIX || mode == ADD ? RL_SRC_ALPHA : RL_ONE;
    bool adds = mode == ADD || mode == PREMULTIPLIED_ADD;
    rlDrawRenderBatchActive();
    rlSetBlendFactorsSeparate(source, adds ? RL_ONE : RL_ONE_MINUS_SRC_ALPHA,
                              adds ? RL_ZERO : RL_ONE, adds ? RL_ONE : RL_ONE_MINUS_SRC_ALPHA,
                              RL_FUNC_ADD, RL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM_SEPARATE);
    game.blend = mode;
}

static void begin_screen(void) {
    BeginTextureMode(game.screen);
    game.blend = -1;
}

/* ---- opening, ticks and frames ---- */

int32_t slug_game_open(const char *title, int32_t width, int32_t height, int32_t scale) {
    if (arcade.open) {
        return SLUG_ARCADE_ALREADY_OPEN;
    }
    if (width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE || scale < 1 ||
        scale > 16) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    memset(&arcade, 0, sizeof arcade);
    free(game.record);
    memset(&game, 0, sizeof game);
    arcade.colour = true;
    arcade.width = width;
    arcade.height = height;
    arcade.scale = scale;
    game.blend = -1;
    game.owed = TICK;
    SetTraceLogLevel(LOG_WARNING);
    const char *script = getenv("SLUG_ARCADE_HEADLESS");
    if (script != NULL) {
        int32_t status = slug_arcade_headless_open(script);
        if (status != SLUG_ARCADE_OK) {
            return status;
        }
    } else {
        InitWindow(width * scale, height * scale, title);
        if (!IsWindowReady()) {
            return SLUG_ARCADE_NO_WINDOW;
        }
        SetExitKey(KEY_NULL); /* Escape is the program's to use. */
        InitAudioDevice();
        arcade.audio = IsAudioDeviceReady();
        game.screen = LoadRenderTexture(width, height);
        begin_screen();
        ClearBackground(BLACK);
        arcade.started = GetTime();
    }
    arcade.open = true;
    return SLUG_ARCADE_OK;
}

bool slug_game_tick(void) {
    if (drawing() != SLUG_ARCADE_OK) {
        return false;
    }
    game.ticking = true;
    if (arcade.headless) {
        bool due = !game.ticked;
        game.ticked = true;
        return due;
    }
    if (game.owed < TICK) {
        return false;
    }
    game.owed -= TICK;
    memcpy(game.hit, game.latched, sizeof game.hit);
    memset(game.latched, 0, sizeof game.latched);
    return true;
}

/* A program with its own loop never ticks, and sees each frame's presses. */
bool slug_game_pressed(int code) {
    if (game.ticking) {
        return game.hit[code];
    }
    return code >= MOUSE_CODE ? IsMouseButtonPressed(code - MOUSE_CODE) : IsKeyPressed(code);
}

/* Keeps what was pressed this frame until an update has seen it. */
static void latch(void) {
    for (int key = 1; key < 349; key++) {
        game.latched[key] = game.latched[key] || IsKeyPressed(key);
    }
    for (int button = 0; button < 3; button++) {
        game.latched[MOUSE_CODE + button] =
            game.latched[MOUSE_CODE + button] || IsMouseButtonPressed(button);
    }
}

static void unload(slot *at) {
    if (at->is_target) {
        UnloadRenderTexture(at->target);
    } else {
        UnloadTexture(at->texture);
    }
    at->used = false;
}

static void drain(void) {
    for (int i = 0; i < MAX_TEXTURES; i++) {
        if (slots[i].used && slots[i].released) {
            unload(&slots[i]);
        }
    }
}

static void write_record(void) {
    static const char nothing[1] = "";
    const char *text = game.length > 0 ? game.record : nothing;
    for (int i = 0; i < arcade.capture_count; i++) {
        if (arcade.captures[i].frame != arcade.frames) {
            continue;
        }
        char path[4096];
        snprintf(path, sizeof path, "%s/frame-%lld.txt", arcade.out_dir,
                 (long long)arcade.frames);
        FILE *file = fopen(path, "wb");
        if (file != NULL) {
            fwrite(text, 1, game.length, file);
            fclose(file);
        }
    }
    if (arcade.record != NULL) {
        fprintf(arcade.record, "frame %lld\n", (long long)arcade.frames);
        fwrite(text, 1, game.length, arcade.record);
    }
    if (arcade.hashes != NULL) {
        /* FNV-1a, 64-bit, written little-endian. */
        uint64_t hash = 0xcbf29ce484222325u;
        for (size_t i = 0; i < game.length; i++) {
            hash = (hash ^ (unsigned char)text[i]) * 0x100000001b3u;
        }
        unsigned char out[8];
        for (int i = 0; i < 8; i++) {
            out[i] = (unsigned char)(hash >> (8 * i));
        }
        fwrite(out, 1, sizeof out, arcade.hashes);
    }
}

bool slug_game_frame(void) {
    if (arcade.headless) {
        /* A target or camera left open ends with its frame. */
        slug_game_screen();
        slug_game_camera_end();
        write_record();
        game.length = 0;
        if (game.record != NULL) {
            game.record[0] = '\0';
        }
        game.ticked = false;
        arcade.frames++;
        slug_arcade_apply_script();
        return arcade.end_frame < 0 || arcade.frames < arcade.end_frame;
    }
    latch();
    /* A frame that is nearly on time counts as one update exactly, so that
     * jitter does not give none one frame and two the next. */
    double took = arcade.took;
    if (fabs(took - TICK) < 0.002) {
        took = TICK;
    }
    game.owed += took > 0.25 ? 0.25 : took;
    drain();
    begin_screen();
    arcade.frames++;
    return !WindowShouldClose();
}

/* Draws the screen into the window, which the caller then shows. */
void slug_game_show(void) {
    /* A target or camera left open ends with its frame. */
    slug_game_screen();
    slug_game_camera_end();
    EndTextureMode();
    BeginDrawing();
    ClearBackground(BLACK);
    game.blend = -1;
    blend(PREMULTIPLIED);
    /* A target's rows run upwards, hence the negative height. */
    DrawTexturePro(game.screen.texture,
                   (Rectangle){0, 0, (float)arcade.width, -(float)arcade.height},
                   (Rectangle){0, 0, (float)(arcade.width * arcade.scale),
                               (float)(arcade.height * arcade.scale)},
                   (Vector2){0, 0}, 0, WHITE);
    EndBlendMode();
    EndDrawing();
}

/* Called while the window, if there is one, is still open. */
void slug_game_close(void) {
    if (!arcade.headless) {
        EndTextureMode();
        for (int i = 0; i < MAX_TEXTURES; i++) {
            if (slots[i].used) {
                unload(&slots[i]);
            }
        }
        UnloadRenderTexture(game.screen);
    }
    free(game.record);
    game.record = NULL;
    game.length = game.capacity = 0;
    session++;
}

/* ---- shapes and text ---- */

int32_t slug_game_clear(uint32_t rgb) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    record("clear #%06x\n", (unsigned)(rgb & 0xffffff));
    if (!arcade.headless) {
        ClearBackground(colour(rgb, 255));
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_rect(double x, double y, double width, double height, uint32_t rgb,
                       int32_t alpha, bool add, bool fill) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(4, x, y, width, height) || width < 0 || height < 0) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    record("rect %.2f %.2f %.2f %.2f", tidy(x), tidy(y), tidy(width), tidy(height));
    record_look(rgb, alpha, add);
    record(fill ? "\n" : " outline\n");
    if (!arcade.headless) {
        blend(add ? ADD : MIX);
        Rectangle bounds = {(float)x, (float)y, (float)width, (float)height};
        if (fill) {
            DrawRectangleRec(bounds, colour(rgb, alpha));
        } else {
            DrawRectangleLinesEx(bounds, 1, colour(rgb, alpha));
        }
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_line(double x1, double y1, double x2, double y2, double thickness,
                       uint32_t rgb, int32_t alpha, bool add) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(5, x1, y1, x2, y2, thickness) || thickness < 0) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    record("line %.2f %.2f %.2f %.2f %.2f", tidy(x1), tidy(y1), tidy(x2), tidy(y2),
           tidy(thickness));
    record_look(rgb, alpha, add);
    record("\n");
    if (!arcade.headless) {
        blend(add ? ADD : MIX);
        DrawLineEx((Vector2){(float)x1, (float)y1}, (Vector2){(float)x2, (float)y2},
                   (float)thickness, colour(rgb, alpha));
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_circle(double x, double y, double radius, uint32_t rgb, int32_t alpha,
                         bool add, bool fill) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(3, x, y, radius) || radius < 0) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    record("circle %.2f %.2f %.2f", tidy(x), tidy(y), tidy(radius));
    record_look(rgb, alpha, add);
    record(fill ? "\n" : " outline\n");
    if (!arcade.headless) {
        blend(add ? ADD : MIX);
        if (fill) {
            DrawCircleV((Vector2){(float)x, (float)y}, (float)radius, colour(rgb, alpha));
        } else {
            DrawCircleLinesV((Vector2){(float)x, (float)y}, (float)radius, colour(rgb, alpha));
        }
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_triangle(double x1, double y1, double x2, double y2, double x3, double y3,
                           uint32_t rgb, int32_t alpha, bool add, bool fill) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(6, x1, y1, x2, y2, x3, y3)) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    record("triangle %.2f %.2f %.2f %.2f %.2f %.2f", tidy(x1), tidy(y1), tidy(x2), tidy(y2),
           tidy(x3), tidy(y3));
    record_look(rgb, alpha, add);
    record(fill ? "\n" : " outline\n");
    if (!arcade.headless) {
        blend(add ? ADD : MIX);
        Vector2 a = {(float)x1, (float)y1}, b = {(float)x2, (float)y2},
                c = {(float)x3, (float)y3};
        /* raylib fills a triangle only when it is wound one way. */
        if ((x2 - x1) * (y3 - y1) - (y2 - y1) * (x3 - x1) > 0) {
            Vector2 swapped = b;
            b = c;
            c = swapped;
        }
        if (fill) {
            DrawTriangle(a, b, c, colour(rgb, alpha));
        } else {
            DrawTriangleLines(a, b, c, colour(rgb, alpha));
        }
    }
    return SLUG_ARCADE_OK;
}

/* The advances of raylib's default font, for ASCII 32 to 126. It loads with
 * the window, so a headless run measures from these, and both agree. */
static const uint8_t FONT_WIDTHS[95] = {
    3, 1, 4, 6, 5, 7, 6, 2, 3, 3, 5, 5, 2, 4, 1, 7, 5, 2, 5, 5, 5, 5, 5, 5, 5, 5, 1, 1, 3, 4,
    3, 6, 7, 6, 6, 6, 6, 6, 6, 6, 6, 3, 5, 6, 5, 7, 6, 6, 6, 6, 6, 6, 7, 6, 7, 7, 6, 6, 6, 2,
    7, 2, 3, 5, 2, 5, 5, 5, 5, 5, 4, 5, 5, 1, 2, 5, 2, 5, 5, 5, 5, 5, 5, 5, 4, 5, 5, 5, 5, 5,
    5, 3, 1, 3, 4,
};

int64_t slug_game_text_width(const char *text, int32_t scale) {
    int64_t width = 0;
    for (const unsigned char *at = (const unsigned char *)text; *at != '\0'; at++) {
        if ((*at & 0xC0) == 0x80) {
            continue; /* The rest of a character past ASCII, drawn as '?'. */
        }
        int glyph = *at >= 32 && *at < 127 ? *at - 32 : '?' - 32;
        width += (FONT_WIDTHS[glyph] + 1) * (int64_t)scale;
    }
    return width > 0 ? width - scale : 0;
}

int32_t slug_game_text(double x, double y, const char *text, int32_t scale, uint32_t rgb,
                       int32_t alpha, bool add) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(2, x, y) || scale < 1 || scale > 64) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    record("text %.2f %.2f %d \"%s\"", tidy(x), tidy(y), (int)scale, text);
    record_look(rgb, alpha, add);
    record("\n");
    if (!arcade.headless) {
        blend(add ? ADD : MIX);
        DrawTextEx(GetFontDefault(), text, (Vector2){(float)floor(x), (float)floor(y)},
                   (float)(FONT_SIZE * scale), (float)scale, colour(rgb, alpha));
    }
    return SLUG_ARCADE_OK;
}

/* ---- textures ---- */

/* Makes a handle, and in a window a texture from `image`, or a target of its
 * size when there is no image. */
static int32_t make(int32_t width, int32_t height, const Image *image, bool smooth,
                    slug_game_texture **out) {
    slug_game_texture *handle = malloc(sizeof *handle);
    if (handle == NULL) {
        return SLUG_ARCADE_BAD_TEXTURE;
    }
    *handle = (slug_game_texture){-1, session, game.textures + 1, image == NULL, width, height, NULL, false, false, 0};
    if (!arcade.headless) {
        drain();
        int free_slot = 0;
        while (free_slot < MAX_TEXTURES && slots[free_slot].used) {
            free_slot++;
        }
        if (free_slot == MAX_TEXTURES) {
            free(handle);
            return SLUG_ARCADE_BAD_TEXTURE;
        }
        slot *at = &slots[free_slot];
        *at = (slot){.used = true, .is_target = image == NULL, .width = width, .height = height};
        if (image == NULL) {
            at->target = LoadRenderTexture(width, height);
            at->texture = at->target.texture;
            /* Loading leaves the screen's picture unbound. */
            EndTextureMode();
            BeginTextureMode(at->target);
            ClearBackground(BLANK);
            EndTextureMode();
            if (game.target == 0) {
                begin_screen();
            }
        } else {
            at->texture = LoadTextureFromImage(*image);
        }
        if (at->texture.id == 0) {
            free(handle);
            at->used = false;
            return SLUG_ARCADE_BAD_TEXTURE;
        }
        SetTextureFilter(at->texture,
                         smooth ? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT);
        handle->slot = free_slot;
    }
    game.textures++;
    *out = handle;
    return SLUG_ARCADE_OK;
}

/* The picture a PNG holds, or one without data when it holds none that fits.
 * The caller unloads it. */
static Image read_png(const uint8_t *data, size_t length) {
    Image image = {0};
    if (length == 0 || length > 0x7FFFFFFF) {
        return image;
    }
    SetTraceLogLevel(LOG_NONE);
    image = LoadImageFromMemory(".png", data, (int)length);
    SetTraceLogLevel(LOG_WARNING);
    if (image.data != NULL && (image.width > MAX_SIDE || image.height > MAX_SIDE)) {
        UnloadImage(image);
        image = (Image){0};
    }
    return image;
}

int32_t slug_game_png(const uint8_t *data, size_t length, bool smooth, slug_game_texture **out) {
    *out = NULL;
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    Image image = read_png(data, length);
    if (image.data == NULL) {
        return SLUG_ARCADE_BAD_IMAGE;
    }
    status = make(image.width, image.height, &image, smooth, out);
    UnloadImage(image);
    return status;
}

int32_t slug_game_pixels(int32_t width, int32_t height, const uint8_t *rgba, size_t length,
                         bool smooth, slug_game_texture **out) {
    *out = NULL;
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE ||
        length != (size_t)width * (size_t)height * 4) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    Image image = {(void *)rgba, width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    return make(width, height, &image, smooth, out);
}

int32_t slug_game_target(int32_t width, int32_t height, bool smooth, slug_game_texture **out) {
    *out = NULL;
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    if (game.camera) {
        return SLUG_ARCADE_NESTED;
    }
    return make(width, height, NULL, smooth, out);
}

int64_t slug_game_width(slug_game_texture *texture) {
    return texture->width;
}

int64_t slug_game_height(slug_game_texture *texture) {
    return texture->height;
}

void slug_game_release(slug_game_texture *texture) {
    if (texture == NULL) {
        return;
    }
    if (texture->session == session && texture->slot >= 0) {
        slots[texture->slot].released = true;
    }
    free(texture->pixels);
    free(texture);
}

static bool dumping(void) {
    for (int i = 0; i < arcade.capture_count; i++) {
        if (arcade.captures[i].frame == arcade.frames) {
            return true;
        }
    }
    return false;
}

/* Called as a canvas is drawn. A headless run records a checksum of its
 * pixels, and writes them as they are now in a frame the script dumps. */
static void show_canvas(slug_game_texture *canvas) {
    if (!arcade.headless) {
        if (canvas->stale) {
            /* Draws waiting in the batch show what the canvas held. */
            rlDrawRenderBatchActive();
            UpdateTexture(slots[canvas->slot].texture, canvas->pixels);
            canvas->stale = false;
        }
        return;
    }
    if (canvas->unhashed) {
        /* FNV-1a, 64-bit. */
        size_t size = (size_t)canvas->width * (size_t)canvas->height * 4;
        uint64_t hash = 0xcbf29ce484222325u;
        for (size_t i = 0; i < size; i++) {
            hash = (hash ^ canvas->pixels[i]) * 0x100000001b3u;
        }
        canvas->hash = hash;
        canvas->unhashed = false;
    }
    record(" canvas=%016llx", (unsigned long long)canvas->hash);
    if (dumping()) {
        char path[4096];
        snprintf(path, sizeof path, "%s/frame-%lld-texture-%u.png", arcade.out_dir,
                 (long long)arcade.frames, (unsigned)canvas->id);
        Image image = {canvas->pixels, canvas->width, canvas->height, 1,
                       PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        ExportImage(image, path);
    }
}

int32_t slug_game_draw(slug_game_texture *texture, double x, double y, double angle,
                       double scale_x, double scale_y, int32_t from_x, int32_t from_y,
                       int32_t width, int32_t height, uint32_t tint, int32_t alpha, bool add) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (texture->session != session) {
        return SLUG_ARCADE_BAD_TEXTURE;
    }
    if (texture->id == game.target) {
        return SLUG_ARCADE_NESTED; /* Into itself. */
    }
    if (width == 0 && height == 0) {
        width = texture->width;
        height = texture->height;
    }
    if (!finite_all(5, x, y, angle, scale_x, scale_y) || from_x < 0 || from_y < 0 ||
        width <= 0 || height <= 0 || from_x > texture->width - width ||
        from_y > texture->height - height) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    record("texture %u %.2f %.2f %.2f %.2f %.2f", (unsigned)texture->id, tidy(x), tidy(y),
           tidy(angle), tidy(scale_x), tidy(scale_y));
    if (from_x != 0 || from_y != 0 || width != texture->width || height != texture->height) {
        record(" from=%d,%d,%d,%d", (int)from_x, (int)from_y, (int)width, (int)height);
    }
    record_look(tint, alpha, add);
    if (texture->pixels != NULL) {
        show_canvas(texture);
    }
    record("\n");
    if (!arcade.headless) {
        float wide = (float)(fabs(scale_x) * width), high = (float)(fabs(scale_y) * height);
        Rectangle source = {(float)from_x, (float)from_y, (float)width, (float)height};
        if (texture->is_target) {
            /* A target's rows run upwards. */
            source.y = (float)(texture->height - from_y - height);
            source.height = -source.height;
        }
        if (scale_x < 0) {
            source.width = -source.width;
        }
        if (scale_y < 0) {
            source.height = -source.height;
        }
        Color shade = colour(tint, alpha);
        if (texture->is_target) {
            blend(add ? PREMULTIPLIED_ADD : PREMULTIPLIED);
            shade.r = (unsigned char)(shade.r * shade.a / 255);
            shade.g = (unsigned char)(shade.g * shade.a / 255);
            shade.b = (unsigned char)(shade.b * shade.a / 255);
        } else {
            blend(add ? ADD : MIX);
        }
        DrawTexturePro(slots[texture->slot].texture, source,
                       (Rectangle){(float)x, (float)y, wide, high},
                       (Vector2){wide / 2, high / 2}, (float)angle, shade);
    }
    return SLUG_ARCADE_OK;
}

/* ---- canvases ---- */

static int32_t canvas_of(const slug_game_texture *texture) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (texture->session != session) {
        return SLUG_ARCADE_BAD_TEXTURE;
    }
    return texture->pixels == NULL ? SLUG_ARCADE_NOT_CANVAS : SLUG_ARCADE_OK;
}

static void changed(slug_game_texture *canvas) {
    canvas->stale = true;
    canvas->unhashed = true;
}

int32_t slug_game_canvas(int32_t width, int32_t height, const uint8_t *rgba, size_t length,
                         bool filled, bool smooth, slug_game_texture **out) {
    *out = NULL;
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (width <= 0 || height <= 0 || width > MAX_SIDE || height > MAX_SIDE) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    size_t size = (size_t)width * (size_t)height * 4;
    if (filled && length != size) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    uint8_t *pixels = calloc(size, 1);
    if (pixels == NULL) {
        return SLUG_ARCADE_BAD_TEXTURE;
    }
    if (filled) {
        memcpy(pixels, rgba, size);
    }
    Image image = {pixels, width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    status = make(width, height, &image, smooth, out);
    if (status != SLUG_ARCADE_OK) {
        free(pixels);
        return status;
    }
    (*out)->pixels = pixels;
    (*out)->unhashed = true;
    return SLUG_ARCADE_OK;
}

int32_t slug_game_png_canvas(const uint8_t *data, size_t length, bool smooth,
                             slug_game_texture **out) {
    *out = NULL;
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    Image image = read_png(data, length);
    if (image.data == NULL) {
        return SLUG_ARCADE_BAD_IMAGE;
    }
    /* A PNG may hold grey, colour or a palette; a canvas holds one of them. */
    ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    status = slug_game_canvas(image.width, image.height, image.data,
                              (size_t)image.width * (size_t)image.height * 4, true, smooth, out);
    UnloadImage(image);
    return status;
}

int32_t slug_game_replace(slug_game_texture *canvas, const uint8_t *rgba, size_t length) {
    int32_t status = canvas_of(canvas);
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (length != (size_t)canvas->width * (size_t)canvas->height * 4) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    memcpy(canvas->pixels, rgba, length);
    changed(canvas);
    return SLUG_ARCADE_OK;
}

/* The first pixel whose centre is at or past `edge`, kept within `limit`. */
static int first_pixel(double edge, int limit) {
    double at = ceil(edge - 0.5);
    return at < 0 ? 0 : at > limit ? limit : (int)at;
}

int32_t slug_game_fill(slug_game_texture *canvas, double x, double y, double width, double height,
                       uint32_t rgb, int32_t alpha) {
    int32_t status = canvas_of(canvas);
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(4, x, y, width, height)) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    Color shade = colour(rgb, alpha);
    uint8_t pixel[4] = {shade.r, shade.g, shade.b, shade.a};
    int left = first_pixel(x, canvas->width), right = first_pixel(x + width, canvas->width);
    int top = first_pixel(y, canvas->height), bottom = first_pixel(y + height, canvas->height);
    for (int row = top; row < bottom; row++) {
        uint8_t *line = canvas->pixels + (size_t)row * (size_t)canvas->width * 4;
        for (int column = left; column < right; column++) {
            memcpy(line + (size_t)column * 4, pixel, 4);
        }
    }
    changed(canvas);
    return SLUG_ARCADE_OK;
}

/* 16.16 fixed point. Values are rounded to it one at a time and combined as
 * integers, so that no compiler's rounding decides which texel is taken. */
static int64_t fixed(double value) {
    return (int64_t)llround(value * 65536.0);
}

static int64_t within(int64_t at, int32_t size, bool repeat) {
    if (repeat) {
        at %= size;
        return at < 0 ? at + size : at;
    }
    return at < 0 ? 0 : at >= size ? size - 1 : at;
}

/* Samples the part of `source` at (`ox`, `oy`) that is `sw` by `sh` down one
 * column of `canvas`, wrapping or stopping at that part's edges. `at` is the
 * source row, in 16.16, at the centre of the first row written. */
static void sample(slug_game_texture *canvas, slug_game_texture *source, int32_t ox, int32_t oy,
                   int32_t sw, int32_t sh, int left, int right, int from, int to, int64_t u,
                   int64_t at, int64_t move, bool repeat, uint32_t tint) {
    size_t column = (size_t)ox + (size_t)within(u, sw, repeat);
    uint32_t red = (tint >> 16) & 255, green = (tint >> 8) & 255, blue = tint & 255;
    for (int row = from; row < to; row++, at += move) {
        /* Division rounding down, for a position above the source. */
        int64_t whole = at / 65536 - (at % 65536 < 0 ? 1 : 0);
        size_t line = (size_t)oy + (size_t)within(whole, sh, repeat);
        const uint8_t *texel = source->pixels + (line * (size_t)source->width + column) * 4;
        if (texel[3] == 0) {
            continue;
        }
        uint8_t pixel[4] = {(uint8_t)(texel[0] * red / 255), (uint8_t)(texel[1] * green / 255),
                            (uint8_t)(texel[2] * blue / 255), texel[3]};
        uint8_t *target = canvas->pixels + (size_t)row * (size_t)canvas->width * 4;
        for (int across = left; across < right; across++) {
            memcpy(target + (size_t)across * 4, pixel, 4);
        }
    }
}

/* The source row at the centre of row `from`, for `v` at `top`, in 16.16. */
static int64_t row_at(int from, int64_t top, int64_t v, int64_t move) {
    /* From `top` to the centre of the first row drawn, then that many steps. */
    int64_t down = (int64_t)from * 65536 + 32768 - top;
    return v + (down / 65536) * move + (down % 65536) * move / 65536;
}

int32_t slug_game_column(slug_game_texture *canvas, slug_game_texture *source, double x,
                         double top, double bottom, double width, double u, double v, double step,
                         bool repeat, uint32_t tint) {
    int32_t status = canvas_of(canvas);
    if (status == SLUG_ARCADE_OK) {
        status = canvas_of(source);
    }
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (canvas == source) {
        return SLUG_ARCADE_NESTED;
    }
    /* A step past this would leave no two rows of a source neighbours, and
     * keeping within it keeps the arithmetic below in range. */
    if (!finite_all(7, x, top, bottom, width, u, v, step) || fabs(step) > MAX_SIDE) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    int left = first_pixel(x, canvas->width), right = first_pixel(x + width, canvas->width);
    int from = first_pixel(top, canvas->height), to = first_pixel(bottom, canvas->height);
    if (left >= right || from >= to) {
        return SLUG_ARCADE_OK;
    }
    int64_t move = fixed(step);
    sample(canvas, source, 0, 0, source->width, source->height, left, right, from, to,
           (int64_t)floor(u), row_at(from, fixed(top), fixed(v), move), move, repeat, tint);
    changed(canvas);
    return SLUG_ARCADE_OK;
}

/* A column record, big-endian: x, fromX, fromY, width and height, each 16
 * bits; red, green, blue and flags, whose low bit repeats and whose others
 * are 0; top, bottom and u, each 16 bits; then v and step, signed 16.16. What
 * neighbouring records of one column tend to share comes first. */
#define RECORD 28

static uint32_t half(const uint8_t *at) {
    return (uint32_t)at[0] << 8 | at[1];
}

static int32_t word(const uint8_t *at) {
    return (int32_t)(half(at) << 16 | half(at + 2));
}

int32_t slug_game_columns(slug_game_texture *canvas, slug_game_texture *source,
                          const uint8_t *records, size_t length) {
    int32_t status = canvas_of(canvas);
    if (status == SLUG_ARCADE_OK) {
        status = canvas_of(source);
    }
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (canvas == source) {
        return SLUG_ARCADE_NESTED;
    }
    if (length % RECORD != 0) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    /* Every record is checked before any is drawn. */
    for (const uint8_t *r = records; r < records + length; r += RECORD) {
        int32_t from_x = (int32_t)half(r + 2), from_y = (int32_t)half(r + 4);
        int32_t width = (int32_t)half(r + 6), height = (int32_t)half(r + 8);
        int64_t step = word(r + 24);
        if (r[13] > 1 || width == 0 || height == 0 || from_x > source->width - width ||
            from_y > source->height - height || step > (int64_t)MAX_SIDE * 65536 ||
            step < -(int64_t)MAX_SIDE * 65536) {
            return SLUG_ARCADE_BAD_SIZE;
        }
    }
    for (const uint8_t *r = records; r < records + length; r += RECORD) {
        int x = (int)half(r), top = (int)half(r + 14), bottom = (int)half(r + 16);
        int to = bottom > canvas->height ? canvas->height : bottom;
        if (x >= canvas->width || top >= to) {
            continue;
        }
        int64_t move = word(r + 24);
        uint32_t tint = (uint32_t)r[10] << 16 | (uint32_t)r[11] << 8 | r[12];
        sample(canvas, source, (int32_t)half(r + 2), (int32_t)half(r + 4), (int32_t)half(r + 6),
               (int32_t)half(r + 8), x, x + 1, top, to, (int64_t)half(r + 18),
               row_at(top, (int64_t)top * 65536, word(r + 20), move), move, (r[13] & 1) != 0, tint);
    }
    if (length > 0) {
        changed(canvas);
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_copy(slug_game_texture *canvas, slug_game_texture *source, double x, double y,
                       int32_t from_x, int32_t from_y, int32_t width, int32_t height) {
    int32_t status = canvas_of(canvas);
    if (status == SLUG_ARCADE_OK) {
        status = canvas_of(source);
    }
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (canvas == source) {
        return SLUG_ARCADE_NESTED;
    }
    if (width == 0 && height == 0) {
        width = source->width;
        height = source->height;
    }
    if (!finite_all(2, x, y) || from_x < 0 || from_y < 0 || width <= 0 || height <= 0 ||
        from_x > source->width - width || from_y > source->height - height) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    int left = first_pixel(x, canvas->width), right = first_pixel(x + width, canvas->width);
    int top = first_pixel(y, canvas->height), bottom = first_pixel(y + height, canvas->height);
    if (left >= right || top >= bottom) {
        return SLUG_ARCADE_OK;
    }
    /* How far into the part the first pixel written is. */
    int skip_x = (int)floor(left + 0.5 - x), skip_y = (int)floor(top + 0.5 - y);
    for (int row = top; row < bottom; row++) {
        int from_row = skip_y + (row - top);
        from_row = from_row >= height ? height - 1 : from_row;
        const uint8_t *line = source->pixels + (size_t)(from_y + from_row) * (size_t)source->width * 4;
        uint8_t *target = canvas->pixels + (size_t)row * (size_t)canvas->width * 4;
        for (int column = left; column < right; column++) {
            int from_column = skip_x + (column - left);
            from_column = from_column >= width ? width - 1 : from_column;
            const uint8_t *texel = line + (size_t)(from_x + from_column) * 4;
            if (texel[3] != 0) {
                memcpy(target + (size_t)column * 4, texel, 4);
            }
        }
    }
    changed(canvas);
    return SLUG_ARCADE_OK;
}

int32_t slug_game_read(slug_game_texture *canvas, const uint8_t **data, size_t *length) {
    *data = NULL;
    *length = 0;
    int32_t status = canvas_of(canvas);
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    *data = canvas->pixels;
    *length = (size_t)canvas->width * (size_t)canvas->height * 4;
    return SLUG_ARCADE_OK;
}

int32_t slug_game_pixel_at(slug_game_texture *canvas, double x, double y, int64_t *pixel) {
    *pixel = 0;
    int32_t status = canvas_of(canvas);
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!(x >= 0 && y >= 0 && x < canvas->width && y < canvas->height)) {
        return SLUG_ARCADE_OK;
    }
    const uint8_t *at =
        canvas->pixels + ((size_t)y * (size_t)canvas->width + (size_t)x) * 4;
    *pixel = ((int64_t)at[0] << 24) | ((int64_t)at[1] << 16) | ((int64_t)at[2] << 8) | at[3];
    return SLUG_ARCADE_OK;
}

/* ---- targets and the camera ---- */

int32_t slug_game_into(slug_game_texture *target) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (target->session != session || !target->is_target) {
        return SLUG_ARCADE_BAD_TEXTURE;
    }
    if (game.target != 0 || game.camera) {
        return SLUG_ARCADE_NESTED;
    }
    game.target = target->id;
    record("into %u\n", (unsigned)target->id);
    if (!arcade.headless) {
        EndTextureMode();
        BeginTextureMode(slots[target->slot].target);
        game.blend = -1;
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_screen(void) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK || game.target == 0) {
        return status;
    }
    slug_game_camera_end();
    game.target = 0;
    record("screen\n");
    if (!arcade.headless) {
        EndTextureMode();
        begin_screen();
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_camera(double x, double y, double zoom, double angle) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK) {
        return status;
    }
    if (!finite_all(4, x, y, zoom, angle) || zoom <= 0) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    if (game.camera) {
        return SLUG_ARCADE_NESTED;
    }
    game.camera = true;
    record("camera %.2f %.2f %.2f %.2f\n", tidy(x), tidy(y), tidy(zoom), tidy(angle));
    if (!arcade.headless) {
        Camera2D camera = {{(float)arcade.width / 2, (float)arcade.height / 2},
                           {(float)x, (float)y}, (float)angle, (float)zoom};
        BeginMode2D(camera);
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_game_camera_end(void) {
    int32_t status = drawing();
    if (status != SLUG_ARCADE_OK || !game.camera) {
        return status;
    }
    game.camera = false;
    record("camera end\n");
    if (!arcade.headless) {
        EndMode2D();
    }
    return SLUG_ARCADE_OK;
}

/* ---- the mouse, the record and screenshots ---- */

double slug_game_mouse_x(void) {
    if (!arcade.open) {
        return 0;
    }
    return arcade.headless ? arcade.mouse_x : floor((double)GetMouseX() / arcade.scale);
}

double slug_game_mouse_y(void) {
    if (!arcade.open) {
        return 0;
    }
    return arcade.headless ? arcade.mouse_y : floor((double)GetMouseY() / arcade.scale);
}

const char *slug_game_drawn(void) {
    return game.length > 0 ? game.record : "";
}

int32_t slug_game_screenshot(const char *path, int32_t scale) {
    if (arcade.headless) {
        return SLUG_ARCADE_NEEDS_WINDOW;
    }
    if (game.target != 0) {
        return SLUG_ARCADE_NESTED;
    }
    rlDrawRenderBatchActive();
    Image image = LoadImageFromTexture(game.screen.texture);
    if (image.data == NULL) {
        return SLUG_ARCADE_WRITE_FAILED;
    }
    ImageFlipVertical(&image);
    ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
    if (scale > 1) {
        ImageResizeNN(&image, image.width * scale, image.height * scale);
    }
    bool written = ExportImage(image, path);
    UnloadImage(image);
    return written ? SLUG_ARCADE_OK : SLUG_ARCADE_WRITE_FAILED;
}
