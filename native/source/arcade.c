#include "native/source/internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

arcade_state arcade;

static const struct {
    const char *name;
    int key;
} KEYS[] = {
    {"left", KEY_LEFT},     {"right", KEY_RIGHT},   {"up", KEY_UP},
    {"down", KEY_DOWN},     {"space", KEY_SPACE},   {"enter", KEY_ENTER},
    {"escape", KEY_ESCAPE}, {"tab", KEY_TAB},       {"backspace", KEY_BACKSPACE},
    {"shift", KEY_LEFT_SHIFT}, {"control", KEY_LEFT_CONTROL},
    {"a", KEY_A}, {"b", KEY_B}, {"c", KEY_C}, {"d", KEY_D}, {"e", KEY_E},
    {"f", KEY_F}, {"g", KEY_G}, {"h", KEY_H}, {"i", KEY_I}, {"j", KEY_J},
    {"k", KEY_K}, {"l", KEY_L}, {"m", KEY_M}, {"n", KEY_N}, {"o", KEY_O},
    {"p", KEY_P}, {"q", KEY_Q}, {"r", KEY_R}, {"s", KEY_S}, {"t", KEY_T},
    {"u", KEY_U}, {"v", KEY_V}, {"w", KEY_W}, {"x", KEY_X}, {"y", KEY_Y},
    {"z", KEY_Z}, {"0", KEY_ZERO}, {"1", KEY_ONE}, {"2", KEY_TWO},
    {"3", KEY_THREE}, {"4", KEY_FOUR}, {"5", KEY_FIVE}, {"6", KEY_SIX},
    {"7", KEY_SEVEN}, {"8", KEY_EIGHT}, {"9", KEY_NINE},
    {"mouse-left", MOUSE_CODE + MOUSE_BUTTON_LEFT},
    {"mouse-right", MOUSE_CODE + MOUSE_BUTTON_RIGHT},
    {"mouse-middle", MOUSE_CODE + MOUSE_BUTTON_MIDDLE},
};

static int key_code(const char *name, size_t length) {
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        if (strlen(KEYS[i].name) == length && strncmp(KEYS[i].name, name, length) == 0) {
            return KEYS[i].key;
        }
    }
    return -1;
}

/* Parses the headless script. Returns false on a malformed line. */
static bool read_script(const char *path) {
    arcade.end_frame = -1;
    if (path[0] == '\0' || strcmp(path, "-") == 0) {
        arcade.end_frame = UNSCRIPTED_FRAMES;
        return true;
    }
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return false;
    }
    char line[1024];
    bool ok = true;
    while (ok && fgets(line, sizeof line, file) != NULL) {
        char *hash = strchr(line, '#');
        if (hash != NULL) {
            *hash = '\0';
        }
        char *word = strtok(line, " \t\r\n");
        if (word == NULL) {
            continue;
        }
        if (strcmp(word, "end") == 0 || strcmp(word, "dump") == 0 || strcmp(word, "shot") == 0) {
            char *number = strtok(NULL, " \t\r\n");
            char *rest;
            if (number == NULL) {
                ok = false;
                break;
            }
            int64_t frame = strtoll(number, &rest, 10);
            if (*rest != '\0' || frame < 0) {
                ok = false;
            } else if (word[0] == 'e') {
                arcade.end_frame = frame;
            } else if (arcade.capture_count < MAX_EVENTS) {
                arcade.captures[arcade.capture_count++] = (capture){frame, word[0] == 's'};
            } else {
                ok = false;
            }
            continue;
        }
        char *rest;
        int64_t frame = strtoll(word, &rest, 10);
        if (*rest != '\0' || frame < 0 || arcade.event_count == MAX_EVENTS ||
            (arcade.event_count > 0 && frame < arcade.events[arcade.event_count - 1].frame)) {
            ok = false;
            break;
        }
        input_event *event = &arcade.events[arcade.event_count++];
        event->frame = frame;
        event->key_count = 0;
        event->moves_mouse = false;
        for (char *key = strtok(NULL, " \t\r\n"); key != NULL; key = strtok(NULL, " \t\r\n")) {
            if (strcmp(key, "-") == 0) {
                continue;
            }
            if (strncmp(key, "mouse:", 6) == 0) {
                if (sscanf(key + 6, "%d,%d", &event->mouse_x, &event->mouse_y) != 2) {
                    ok = false;
                    break;
                }
                event->moves_mouse = true;
                continue;
            }
            int code = key_code(key, strlen(key));
            if (code < 0 || event->key_count == MAX_KEYS) {
                ok = false;
                break;
            }
            event->keys[event->key_count++] = code;
        }
    }
    fclose(file);
    return ok;
}

/* Sets the held keys for the current frame from the script. */
void slug_arcade_apply_script(void) {
    memcpy(arcade.previous, arcade.held, sizeof arcade.held);
    memset(arcade.held, 0, sizeof arcade.held);
    const input_event *current = NULL;
    for (int i = 0; i < arcade.event_count && arcade.events[i].frame <= arcade.frames; i++) {
        current = &arcade.events[i];
        /* The mouse stays where a line last put it. */
        if (current->moves_mouse) {
            arcade.mouse_x = current->mouse_x;
            arcade.mouse_y = current->mouse_y;
        }
    }
    if (current != NULL) {
        for (int i = 0; i < current->key_count; i++) {
            arcade.held[current->keys[i]] = true;
        }
    }
}

int32_t slug_arcade_headless_open(const char *script) {
    arcade.headless = true;
    const char *out = getenv("SLUG_ARCADE_OUT");
    arcade.out_dir = out != NULL && out[0] != '\0' ? out : ".";
    const char *record = getenv("SLUG_ARCADE_RECORD");
    if (record != NULL && record[0] != '\0') {
        arcade.record = fopen(record, "wb");
    }
    const char *sounds = getenv("SLUG_ARCADE_SOUNDS");
    if (sounds != NULL && sounds[0] != '\0') {
        arcade.sound_log = fopen(sounds, "wb");
    }
    const char *hashes = getenv("SLUG_ARCADE_HASHES");
    if (hashes != NULL && hashes[0] != '\0') {
        arcade.hashes = fopen(hashes, "wb");
    }
    if (!read_script(script)) {
        return SLUG_ARCADE_BAD_SCRIPT;
    }
    for (int i = 0; arcade.colour && i < arcade.capture_count; i++) {
        if (arcade.captures[i].png) {
            return SLUG_ARCADE_BAD_SCRIPT; /* No pixels without a window. */
        }
    }
    slug_arcade_apply_script();
    return SLUG_ARCADE_OK;
}

int32_t slug_arcade_open(const char *title, int32_t width, int32_t height, int32_t rotate,
                         int32_t scale) {
    if (arcade.open) {
        return SLUG_ARCADE_ALREADY_OPEN;
    }
    if (width <= 0 || height <= 0 || width % 8 != 0 || width > 4096 || height > 4096 ||
        rotate < 0 || rotate > 1 || scale < 1 || scale > 16) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    memset(&arcade, 0, sizeof arcade);
    arcade.width = width;
    arcade.height = height;
    arcade.rotate = rotate;
    arcade.scale = scale;
    arcade.shown_width = rotate ? height : width;
    arcade.shown_height = rotate ? width : height;
    arcade.bits_length = (size_t)width / 8 * (size_t)height;
    arcade.bits = calloc(arcade.bits_length, 1);
    arcade.pixels = calloc((size_t)arcade.shown_width * (size_t)arcade.shown_height, sizeof(Color));
    if (arcade.bits == NULL || arcade.pixels == NULL) {
        free(arcade.bits);
        free(arcade.pixels);
        return SLUG_ARCADE_BAD_SIZE;
    }

    SetTraceLogLevel(LOG_WARNING);
    const char *script = getenv("SLUG_ARCADE_HEADLESS");
    if (script != NULL) {
        int32_t status = slug_arcade_headless_open(script);
        if (status != SLUG_ARCADE_OK) {
            free(arcade.bits);
            free(arcade.pixels);
            return status;
        }
    } else {
        InitWindow(arcade.shown_width * scale, arcade.shown_height * scale, title);
        if (!IsWindowReady()) {
            free(arcade.bits);
            free(arcade.pixels);
            return SLUG_ARCADE_NO_WINDOW;
        }
        InitAudioDevice();
        arcade.audio = IsAudioDeviceReady();
        Image image = {arcade.pixels, arcade.shown_width, arcade.shown_height, 1,
                       PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        arcade.texture = LoadTextureFromImage(image);
        SetTextureFilter(arcade.texture, TEXTURE_FILTER_POINT);
        arcade.started = GetTime();
    }
    arcade.open = true;
    return SLUG_ARCADE_OK;
}

int32_t slug_arcade_overlay(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rgb) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    if (arcade.colour) {
        return SLUG_ARCADE_WRONG_MODE;
    }
    if (arcade.overlay_count == MAX_OVERLAYS || width < 0 || height < 0) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    arcade.overlays[arcade.overlay_count++] = (overlay){
        x, y, width, height,
        (Color){(unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8), (unsigned char)rgb, 255}};
    return SLUG_ARCADE_OK;
}

int32_t slug_arcade_present(const uint8_t *bits, size_t length) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    if (arcade.colour) {
        return SLUG_ARCADE_WRONG_MODE;
    }
    if (length != arcade.bits_length) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    memcpy(arcade.bits, bits, length);
    return SLUG_ARCADE_OK;
}

static Color lit_color(int32_t x, int32_t y) {
    for (int i = arcade.overlay_count - 1; i >= 0; i--) {
        const overlay *o = &arcade.overlays[i];
        if (x >= o->x && x < o->x + o->width && y >= o->y && y < o->y + o->height) {
            return o->color;
        }
    }
    return WHITE;
}

/* Converts the presented bits to displayed pixels. */
static void render(void) {
    int32_t row_bytes = arcade.width / 8;
    for (int32_t v = 0; v < arcade.height; v++) {
        for (int32_t u = 0; u < arcade.width; u++) {
            bool lit = (arcade.bits[v * row_bytes + u / 8] >> (u % 8)) & 1;
            int32_t x = arcade.rotate ? v : u;
            int32_t y = arcade.rotate ? arcade.width - 1 - u : v;
            arcade.pixels[y * arcade.shown_width + x] = lit ? lit_color(x, y) : BLACK;
        }
    }
}

static int32_t write_png(const char *path, int32_t scale) {
    render();
    Image image = GenImageColor(arcade.shown_width * scale, arcade.shown_height * scale, BLACK);
    Color *out = image.data;
    for (int32_t y = 0; y < image.height; y++) {
        for (int32_t x = 0; x < image.width; x++) {
            out[y * image.width + x] = arcade.pixels[(y / scale) * arcade.shown_width + x / scale];
        }
    }
    bool ok = ExportImage(image, path);
    UnloadImage(image);
    return ok ? SLUG_ARCADE_OK : SLUG_ARCADE_WRITE_FAILED;
}

static void write_captures(void) {
    for (int i = 0; i < arcade.capture_count; i++) {
        if (arcade.captures[i].frame != arcade.frames) {
            continue;
        }
        char path[4096];
        snprintf(path, sizeof path, "%s/frame-%lld.%s", arcade.out_dir,
                 (long long)arcade.frames, arcade.captures[i].png ? "png" : "bin");
        if (arcade.captures[i].png) {
            write_png(path, 2);
        } else {
            FILE *file = fopen(path, "wb");
            if (file != NULL) {
                fwrite(arcade.bits, 1, arcade.bits_length, file);
                fclose(file);
            }
        }
    }
}

void slug_arcade_loop_sounds(void) {
    for (int i = 0; i < arcade.sound_count; i++) {
        named_sound *named = &arcade.sounds[i];
        if (arcade.audio && named->loaded && named->looping && !IsSoundPlaying(named->sound)) {
            PlaySound(named->sound);
        }
    }
}

bool slug_arcade_frame(void) {
    if (!arcade.open) {
        return false;
    }
    if (arcade.headless) {
        if (arcade.colour) {
            return slug_game_frame();
        }
        write_captures();
        if (arcade.record != NULL) {
            fwrite(arcade.bits, 1, arcade.bits_length, arcade.record);
        }
        if (arcade.hashes != NULL) {
            /* FNV-1a, 64-bit, written little-endian. */
            uint64_t hash = 0xcbf29ce484222325u;
            for (size_t i = 0; i < arcade.bits_length; i++) {
                hash = (hash ^ arcade.bits[i]) * 0x100000001b3u;
            }
            unsigned char out[8];
            for (int i = 0; i < 8; i++) {
                out[i] = (unsigned char)(hash >> (8 * i));
            }
            fwrite(out, 1, sizeof out, arcade.hashes);
        }
        arcade.frames++;
        slug_arcade_apply_script();
        return arcade.end_frame < 0 || arcade.frames < arcade.end_frame;
    }
    PollInputEvents();
    if (arcade.colour) {
        return slug_game_frame();
    }
    arcade.frames++;
    return !WindowShouldClose();
}

/* Shows the frame in the window. A headless run has none, and `frame` does
 * all of its work. */
void slug_arcade_show(void) {
    if (!arcade.open || arcade.headless) {
        return;
    }
    slug_arcade_loop_sounds();
    if (arcade.colour) {
        slug_game_show();
    } else {
        render();
        UpdateTexture(arcade.texture, arcade.pixels);
        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(arcade.texture,
                       (Rectangle){0, 0, (float)arcade.shown_width, (float)arcade.shown_height},
                       (Rectangle){0, 0, (float)(arcade.shown_width * arcade.scale),
                                   (float)(arcade.shown_height * arcade.scale)},
                       (Vector2){0, 0}, 0, WHITE);
        EndDrawing();
    }
    SwapScreenBuffer();
}

/* Sleeps out the rest of the frame's sixtieth of a second, and does nothing
 * else, so that a profile can tell the sleep from work. */
void slug_arcade_wait(void) {
    if (!arcade.open || arcade.headless) {
        return;
    }
    double left = TICK - (GetTime() - arcade.started);
    if (left > 0) {
        WaitTime(left);
    }
    double now = GetTime();
    arcade.took = now - arcade.started;
    arcade.started = now;
}

static int named_key(const char *key) {
    return key_code(key, strlen(key));
}

bool slug_arcade_down(const char *key) {
    int code = named_key(key);
    if (!arcade.open || code < 0) {
        return false;
    }
    if (arcade.headless) {
        return arcade.held[code];
    }
    return code >= MOUSE_CODE ? IsMouseButtonDown(code - MOUSE_CODE) : IsKeyDown(code);
}

bool slug_arcade_pressed(const char *key) {
    int code = named_key(key);
    if (!arcade.open || code < 0) {
        return false;
    }
    if (arcade.headless) {
        return arcade.held[code] && !arcade.previous[code];
    }
    if (arcade.colour) {
        return slug_game_pressed(code);
    }
    return code >= MOUSE_CODE ? IsMouseButtonPressed(code - MOUSE_CODE) : IsKeyPressed(code);
}

int64_t slug_arcade_frame_count(void) {
    return arcade.frames;
}

int32_t slug_arcade_screenshot(const char *path, int32_t scale) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    if (scale < 1 || scale > 16) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    if (arcade.colour) {
        return slug_game_screenshot(path, scale);
    }
    return write_png(path, scale);
}

static void unload_sound(named_sound *named) {
    for (int i = 0; i < named->alias_count; i++) {
        UnloadSoundAlias(named->aliases[i]);
    }
    named->alias_count = 0;
    named->next_alias = 0;
    if (named->loaded) {
        UnloadSound(named->sound);
        named->loaded = false;
    }
}

void slug_arcade_close(void) {
    if (!arcade.open) {
        return;
    }
    for (int i = 0; i < arcade.sound_count; i++) {
        unload_sound(&arcade.sounds[i]);
    }
    arcade.sound_count = 0;
    if (!arcade.headless) {
        if (arcade.audio) {
            CloseAudioDevice();
        }
        if (arcade.colour) {
            slug_game_close();
        } else {
            UnloadTexture(arcade.texture);
        }
        CloseWindow();
    } else {
        if (arcade.colour) {
            slug_game_close();
        }
        if (arcade.sound_log != NULL) {
            fclose(arcade.sound_log);
        }
        if (arcade.record != NULL) {
            fclose(arcade.record);
        }
        if (arcade.hashes != NULL) {
            fclose(arcade.hashes);
        }
    }
    free(arcade.bits);
    free(arcade.pixels);
    arcade.open = false;
}

static named_sound *find_sound(const char *name) {
    for (int i = 0; i < arcade.sound_count; i++) {
        if (strcmp(arcade.sounds[i].name, name) == 0) {
            return &arcade.sounds[i];
        }
    }
    return NULL;
}

int32_t slug_arcade_sound(const char *name, const uint8_t *samples, size_t length,
                          int32_t rate) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    size_t name_length = strlen(name);
    if (name_length == 0 || name_length >= MAX_SOUND_NAME || length == 0 ||
        length > 0x7FFFFFFF || rate < 1000 || rate > 96000) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    named_sound *named = find_sound(name);
    if (named == NULL) {
        if (arcade.sound_count == MAX_SOUNDS) {
            return SLUG_ARCADE_BAD_SIZE;
        }
        named = &arcade.sounds[arcade.sound_count++];
        memset(named, 0, sizeof *named);
        memcpy(named->name, name, name_length + 1);
    } else {
        unload_sound(named);
    }
    named->looping = false;
    if (arcade.audio) {
        /* 8-bit unsigned mono; raylib copies the samples. */
        Wave wave = {(unsigned int)length, (unsigned int)rate, 8, 1, (void *)samples};
        named->sound = LoadSoundFromWave(wave);
        named->loaded = true;
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_arcade_play(const char *name, int32_t mode) {
    static const char *const OPERATIONS[] = {"play", "loop", "stop"};
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    named_sound *named = find_sound(name);
    if (named == NULL) {
        return SLUG_ARCADE_UNKNOWN_SOUND;
    }
    if (mode < 0 || mode > 2) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    if (arcade.sound_log != NULL) {
        fprintf(arcade.sound_log, "%lld %s %s\n", (long long)arcade.frames, OPERATIONS[mode], name);
    }
    named->looping = mode == 1;
    if (named->loaded) {
        if (mode == 2) {
            StopSound(named->sound);
        } else {
            /* As made: a `loop` before may have set its own. */
            SetSoundVolume(named->sound, 1);
            SetSoundPitch(named->sound, 1);
            PlaySound(named->sound);
        }
    }
    return SLUG_ARCADE_OK;
}

static bool valid_mix(double volume, double pitch) {
    return volume >= 0 && volume <= 1 && pitch >= 0.1 && pitch <= 10;
}

int32_t slug_arcade_loop(const char *name, double volume, double pitch) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    named_sound *named = find_sound(name);
    if (named == NULL) {
        return SLUG_ARCADE_UNKNOWN_SOUND;
    }
    if (!valid_mix(volume, pitch)) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    if (arcade.sound_log != NULL) {
        if (volume == 1 && pitch == 1) {
            fprintf(arcade.sound_log, "%lld loop %s\n", (long long)arcade.frames, name);
        } else {
            fprintf(arcade.sound_log, "%lld loop %s %.2f %.2f\n", (long long)arcade.frames, name,
                    volume, pitch);
        }
    }
    named->looping = true;
    if (named->loaded) {
        SetSoundVolume(named->sound, (float)volume);
        SetSoundPitch(named->sound, (float)pitch);
        PlaySound(named->sound);
    }
    return SLUG_ARCADE_OK;
}

int32_t slug_arcade_wav(const char *name, const uint8_t *data, size_t length) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    if (length == 0 || length > 0x7FFFFFFF) {
        return SLUG_ARCADE_BAD_SOUND;
    }
    Wave wave = LoadWaveFromMemory(".wav", data, (int)length);
    if (wave.data == NULL || wave.frameCount == 0) {
        UnloadWave(wave);
        return SLUG_ARCADE_BAD_SOUND;
    }
    /* Make room for the name with a placeholder, then give it the wave. */
    static const uint8_t silence = 128;
    int32_t status = slug_arcade_sound(name, &silence, 1, 22050);
    if (status == SLUG_ARCADE_OK && arcade.audio) {
        named_sound *named = find_sound(name);
        unload_sound(named);
        named->sound = LoadSoundFromWave(wave);
        named->loaded = true;
    }
    UnloadWave(wave);
    return status;
}

int32_t slug_arcade_effect(const char *name, double volume, double pitch) {
    if (!arcade.open) {
        return SLUG_ARCADE_NOT_OPEN;
    }
    named_sound *named = find_sound(name);
    if (named == NULL) {
        return SLUG_ARCADE_UNKNOWN_SOUND;
    }
    if (!valid_mix(volume, pitch)) {
        return SLUG_ARCADE_BAD_SIZE;
    }
    if (arcade.sound_log != NULL) {
        fprintf(arcade.sound_log, "%lld effect %s %.2f %.2f\n", (long long)arcade.frames, name,
                volume, pitch);
    }
    if (!named->loaded) {
        return SLUG_ARCADE_OK;
    }
    /* A silent copy if there is one, another while there is room, else the
     * one that started longest ago. */
    int at = 0;
    while (at < named->alias_count && IsSoundPlaying(named->aliases[at])) {
        at++;
    }
    if (at == named->alias_count) {
        if (at < MAX_ALIASES) {
            named->aliases[named->alias_count++] = LoadSoundAlias(named->sound);
        } else {
            at = named->next_alias;
            named->next_alias = (at + 1) % MAX_ALIASES;
        }
    }
    SetSoundVolume(named->aliases[at], (float)volume);
    SetSoundPitch(named->aliases[at], (float)pitch);
    PlaySound(named->aliases[at]);
    return SLUG_ARCADE_OK;
}
