#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE // readlink under strict C
#endif

#include "purr/platform.h"
#include "purr/time.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "embedded.h"
#include "input.h"
#include "own_file.h"
#include "players.h"
#include "script.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif !defined(__wasm__)
#include <unistd.h>
#endif

// The game's pack of assets (purr/pack.h), as its build left it with the program: beside it as <program>.pack on
// a desktop, and in its page on the web. A game inside another program is handed its pack (purr_embed_desc.pack).
#if !defined(__wasm__) && !defined(__ANDROID__) && !defined(PURR_IOS)
// The program's own path, with its extension replaced by .pack: what purr build and purr_add_game put a game's
// assets in, beside it. False where the program's own path can't be had.
static bool pack_path(char path[4096])
{
#ifdef _WIN32
    const DWORD n = GetModuleFileNameA(NULL, path, 4096);
    if (!n || n >= 4096) return false;
#elif defined(__APPLE__)
    uint32_t n = 4096;
    if (_NSGetExecutablePath(path, &n) != 0) return false;
#else
    const ssize_t n = readlink("/proc/self/exe", path, 4096 - 1);
    if (n <= 0) return false;
    path[n] = '\0';
#endif
    char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    const char *backslash = strrchr(path, '\\');
    if (dot && (!slash || dot > slash) && (!backslash || dot > backslash)) *dot = '\0';
    if (strlen(path) + 6 >= 4096) return false;
    strcat(path, ".pack");
    return true;
}

static uint8_t *pack_beside(size_t *size, uint64_t progress[2])
{
    *size = 0;
    char path[4096];
    if (!pack_path(path)) return NULL;
    return purr_platform_read_counted(path, size, progress);
}

static void read_room_is(const uint8_t *bytes, size_t room);

// The pack read ahead (purr_platform_pack_ahead), if one was: its bytes, known as a read's are
static uint8_t *pack_read_ahead(size_t *size, uint64_t progress[2])
{
    char path[4096];
    size_t room = 0;
    uint8_t *bytes = pack_path(path) ? purr_jobs_read_ahead_take(path, size, &room) : NULL;
    if (!bytes) return NULL;
    read_room_is(bytes, room);
    if (progress) {
        __atomic_store_n(&progress[1], (uint64_t)*size, __ATOMIC_RELAXED);
        __atomic_store_n(&progress[0], (uint64_t)*size, __ATOMIC_RELAXED);
    }
    return bytes;
}

void purr_platform_pack_ahead(void)
{
    char path[4096];
    if (pack_path(path)) purr_jobs_read_ahead(path);
}
#else
#ifdef __wasm__
#include "purr_web.h"

static uint8_t *pack_beside(size_t *size, uint64_t progress[2])
{
    *size = purr_web_pack_size();
    if (!*size) return NULL;
    uint8_t *bytes = malloc(*size);
    if (!bytes) abort();
    purr_web_pack_copy(bytes); // The page fetched it (purr.js)
    if (progress) {
        __atomic_store_n(&progress[1], (uint64_t)*size, __ATOMIC_RELAXED);
        __atomic_store_n(&progress[0], (uint64_t)*size, __ATOMIC_RELAXED);
    }
    return bytes;
}
#else
// The other program hands the game's pack over (purr_embed_desc.pack)
static uint8_t *pack_beside(size_t *size, uint64_t progress[2])
{
    (void)progress;
    *size = 0;
    return NULL;
}
#endif

static uint8_t *pack_read_ahead(size_t *size, uint64_t progress[2])
{
    (void)size;
    (void)progress;
    return NULL;
}

void purr_platform_pack_ahead(void)
{
}
#endif

uint8_t *purr_platform_pack(size_t *size)
{
    uint8_t *ahead = pack_read_ahead(size, NULL);
    return ahead ? ahead : pack_beside(size, NULL);
}

uint8_t *purr_platform_pack_counted(size_t *size, uint64_t progress[2])
{
    if (progress) {
        __atomic_store_n(&progress[0], 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&progress[1], 0u, __ATOMIC_RELAXED);
    }
    uint8_t *ahead = pack_read_ahead(size, progress);
    return ahead ? ahead : pack_beside(size, progress);
}

#ifndef __wasm__
// A file's size in 64 bits (Windows' long is 32, and a pack can be more than 2 GB), with `f` back at its start
static int64_t file_length(FILE *f)
{
#ifdef _WIN32
    const int64_t length = _fseeki64(f, 0, SEEK_END) == 0 ? _ftelli64(f) : -1;
    _fseeki64(f, 0, SEEK_SET);
#else
    const int64_t length = fseek(f, 0, SEEK_END) == 0 ? (int64_t)ftell(f) : -1;
    fseek(f, 0, SEEK_SET);
#endif
    return length;
}

// A file read in pieces by every thread of the pool at once, each through a handle of its own: a gigabyte from
// the system's cache is mostly its pages being made and filled, which threads do side by side.
enum { READ_PIECE = 8 << 20 };

typedef struct read_pieces {
    const char *path;
    uint8_t *bytes;
    uint64_t length;
    uint32_t next;   // The next piece to read (atomic)
    uint32_t failed; // A piece couldn't be read (atomic)
} read_pieces;

static void read_some(void *context, const uint32_t thread)
{
    (void)thread;
    read_pieces *r = context;
    const uint64_t pieces = (r->length + READ_PIECE - 1u) / READ_PIECE;
    FILE *f = NULL;
    for (;;) {
        const uint64_t i = __atomic_fetch_add(&r->next, 1u, __ATOMIC_RELAXED);
        if (i >= pieces || __atomic_load_n(&r->failed, __ATOMIC_RELAXED)) break;
        if (!f) f = purr_own_file_open(r->path, "rb");
        const uint64_t at = i * READ_PIECE, left = r->length - at;
        const size_t want = left < READ_PIECE ? (size_t)left : (size_t)READ_PIECE;
#ifdef _WIN32
        const bool there = f && _fseeki64(f, (int64_t)at, SEEK_SET) == 0;
#else
        const bool there = f && fseek(f, (long)at, SEEK_SET) == 0;
#endif
        if (!there || fread(r->bytes + at, 1, want, f) != want) __atomic_store_n(&r->failed, 1u, __ATOMIC_RELAXED);
    }
    if (f) fclose(f);
}

// What the last read allocated (purr_platform_read_room)
static const uint8_t *read_last;
static size_t read_last_room;

#if !defined(__ANDROID__) && !defined(PURR_IOS)
static void read_room_is(const uint8_t *bytes, const size_t room)
{
    read_last_room = room;
    __atomic_store_n(&read_last, bytes, __ATOMIC_RELEASE);
}
#endif

size_t purr_platform_read_room(const uint8_t *bytes)
{
    return bytes && bytes == __atomic_load_n(&read_last, __ATOMIC_ACQUIRE) ? read_last_room : 0u;
}

size_t purr_platform_read_start(const char *path, void *bytes, const size_t size)
{
    FILE *f = purr_own_file_open(path, "rb");
    if (!f) return 0;
    const size_t length = fread(bytes, 1, size, f);
    fclose(f);
    return length;
}

uint8_t *purr_platform_read_counted(const char *path, size_t *size, uint64_t progress[2])
{
    *size = 0;
    FILE *f = purr_own_file_open(path, "rb");
    if (!f) return NULL;
    const int64_t length = file_length(f);
    // With room after the file's bytes: a pack is loaded where it's read, and lays a little out after its region
    // (purr_pack_give). Memory nothing touches costs nothing.
    const bool fits = length > 0 && (uint64_t)length < (uint64_t)PTRDIFF_MAX / 2u;
    const size_t room = fits ? (size_t)length + (size_t)length / 16u + ((size_t)2u << 20) : 0u;
    uint8_t *bytes = fits ? malloc(room) : NULL;
    if (progress) __atomic_store_n(&progress[1], length > 0 ? (uint64_t)length : 0u, __ATOMIC_RELAXED);
    size_t at = 0;
    const purr_jobs *pool = progress ? NULL : purr_platform_jobs();
    if (bytes && pool && pool->run && (uint64_t)length >= 4u * READ_PIECE) {
        // Nobody's shown how far it got (the host loads it in place, on the thread that runs the pool): at once
        fclose(f);
        f = NULL;
        read_pieces r = {.path = path, .bytes = bytes, .length = (uint64_t)length};
        pool->run(pool->self, read_some, &r);
        if (!r.failed) at = (size_t)length;
    }
    // In pieces, saying how far it got, for another thread to show
    while (f && bytes && at < (size_t)length) {
        const size_t left = (size_t)length - at;
        const size_t got = fread(bytes + at, 1, left < ((size_t)16 << 20) ? left : ((size_t)16 << 20), f);
        if (!got) break;
        at += got;
        if (progress) __atomic_store_n(&progress[0], (uint64_t)at, __ATOMIC_RELAXED);
    }
    if (f) fclose(f);
    if (!bytes || at != (size_t)length) {
        free(bytes);
        return NULL;
    }
    read_last_room = room;
    __atomic_store_n(&read_last, bytes, __ATOMIC_RELEASE);
    *size = at;
    return bytes;
}
#endif

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

// Buttons are found by their offset in the device struct, in the order
// input.h has them, which is devices.h's.
#define BUTTON_AT(device, offset) ((purr_button *)((char *)(device) + (offset)))

#define KEY_OFFSET(name) offsetof(purr_keyboard, name),
#define MOUSE_OFFSET(name) offsetof(purr_mouse, name),
#define PAD_OFFSET(name) offsetof(purr_gamepad, name),
#define DPAD_OFFSET(name) offsetof(purr_gamepad, dpad.name),

static const size_t key_offsets[] = {PURR_KEYBOARD_KEYS(KEY_OFFSET)};
static const size_t mouse_offsets[] = {PURR_MOUSE_BUTTONS(MOUSE_OFFSET)};
static const size_t pad_offsets[] = {PURR_GAMEPAD_BUTTONS(PAD_OFFSET) PURR_DPAD_BUTTONS(DPAD_OFFSET)};

_Static_assert(COUNT_OF(key_offsets) == PURR_KEY_COUNT, "a purr_key for every key");
_Static_assert(COUNT_OF(pad_offsets) == PURR_PAD_COUNT, "a purr_pad_button for every gamepad button");

static purr_frame_fn run_frame;
static void *run_user;
static uint64_t opened;    // When the run opened (purr_time_now_ns)
static double frame_start; // When the frame running, or the last one, started (now())
static double frame_due;   // When the next one comes, on a page
static bool due_asked;     // ...as the frame function asked (purr_platform_next_frame)
static bool quit_asked;    // The program ends after this frame (purr_platform_quit)
static void (*closing)(void); // What the host does then (purr_platform_on_close)

// The screen the devices' positions are on, in logical pixels: the size a run was asked for, or the other
// program's as of its frame. Nothing is drawn on it here.
static int screen_width = 1, screen_height = 1;

// The last frames' lengths, for purr_platform_fps.
static float frame_seconds[32];
static unsigned frames_counted;

// A run (purr_platform_open_headless): frames in made-up time, with made-up devices (script.h). There is no
// window: what a game shows is the program's it runs inside (purr/embed.h), and a run by itself shows nothing.
static bool headless;
static purr_headless_desc headless_run;

// Inside another program's frame (purr/embed.h): what its window read this
// frame stands in for a run's script.
static bool embedded;
static purr_embed_input embedded_input;
static uint32_t embedded_text_at, embedded_touch_at; // The next of the frame's characters and touch events
_Static_assert(PURR_KEY_COUNT <= 8 * sizeof embedded_input.keys, "a bit for every key");

static uint32_t headless_frame; // The frame running, or the last one, counted from 1

static double now(void)
{
    return (double)(purr_time_now_ns() - opened) * 1e-9;
}

void purr_platform_open_headless(const purr_headless_desc *desc)
{
    headless_run = *desc;
    if (headless_run.width <= 0) headless_run.width = 960;
    if (headless_run.height <= 0) headless_run.height = 540;
    screen_width = headless_run.width;
    screen_height = headless_run.height;
#ifdef __wasm__
    // A page's program has no files for a script, and no processes for other players: its frames are the page's
    // timers', in the page's time
    if (headless_run.script || headless_run.interactive || headless_run.players) {
        fprintf(stderr, "purr: --script, --interactive and --players only work on desktop\n");
        exit(2);
    }
#else
    // Which player of the run this is, if it's one of several: its script's lines and its files are its own
    purr_platform_players_configure(&headless_run);
    if (headless_run.interactive && headless_run.script) {
        fprintf(stderr, "purr: use --interactive or --script, not both\n");
        exit(2);
    }
    if (headless_run.interactive && !purr_script_interactive_open(headless_run.interactive)) exit(2);
    // The script first: a line that's wrong says so before anything starts
    if (headless_run.script && !purr_script_load(headless_run.script)) exit(2);
    if (!headless_run.frames && !purr_script_quits() && !headless_run.interactive && !headless_run.ends) {
        fprintf(stderr, "purr: nothing ends this run; add --frames <n>, or a `quit` line in its script\n");
        exit(2);
    }
    // The other players' processes, started before this one has a thread for them to take after
    purr_platform_players_start();
#endif
    headless = true;
    opened = purr_time_now_ns();
}

// A run's frame, once it ran: what its script asks then. PURR_KEEP_RUNNING, or the run's exit code.
static int headless_ran(void)
{
#ifndef __wasm__
    const int code = purr_script_ran(headless_frame);
    if (code != 0 && code != PURR_KEEP_RUNNING) return code;
#else
    const int code = PURR_KEEP_RUNNING;
#endif
    // The game quitting ends the run at this frame, as the script's `quit` does
    const bool last = code == 0 || quit_asked || (headless_run.frames && headless_frame >= headless_run.frames);
    return last ? 0 : PURR_KEEP_RUNNING;
}

void purr_platform_quit(void)
{
    quit_asked = true;
}

void purr_platform_on_close(void (*on_close)(void))
{
    closing = on_close;
}

#ifndef __wasm__
// A paced run (purr_headless_desc.paced): its frames, those whose work took longer than a frame lasts, and the
// longest, in seconds
static uint32_t paced_frames, paced_late;
static double paced_longest;
#endif

_Noreturn static void finish(int code)
{
    // The game quit: the host ends what it began first (its match, its local state)
    void (*const close_host)(void) = quit_asked ? closing : NULL;
    closing = NULL;
    if (close_host) close_host();
#ifndef __wasm__
    if (!purr_script_interactive_close(headless_frame) && code == 0) code = 1;
    if (paced_frames) {
        const double frame = 1.0 / (double)(headless_run.frame_rate ? headless_run.frame_rate : 60u);
        fprintf(stderr, "purr: paced: %u frames of %.1f ms, %u took longer, the longest %.1f ms\n", paced_frames,
                frame * 1e3, paced_late, paced_longest * 1e3);
    }
#endif
    if (headless_run.finished) code = headless_run.finished(code);
#ifdef __wasm__
    purr_web_stop();
#else
    code = purr_platform_players_finish(code); // A run of several players ends as one
#endif
    exit(code);
}

void purr_platform_next_frame(const double seconds)
{
    const double due = frame_start + (seconds > 0.0 ? seconds : 0.0);
    if (!due_asked || due < frame_due) frame_due = due;
    due_asked = true;
}

void purr_platform_begin_again(void)
{
    frame_start = now();
}

static int step(void)
{
    const double start = now();
#ifdef __wasm__
    // A page's frames come on its timers, in its time
    const float seconds = (float)(start - frame_start);
#else
    // A run's time is made up: the same on every machine, every run
    const float seconds = 1.0f / (float)(headless_run.frame_rate ? headless_run.frame_rate : 60u);
#endif
    frame_start = start;
    frame_due = start + 1.0 / 60.0;
    due_asked = false;
    frame_seconds[frames_counted++ % COUNT_OF(frame_seconds)] = seconds;
    headless_frame++;
#ifndef __wasm__
    purr_script_input(headless_frame); // In the devices at this frame's poll
#endif
    int code = run_frame(run_user, seconds);
    if (code == PURR_KEEP_RUNNING) code = headless_ran();
#ifndef __wasm__
    // In a run of several players: what this one sent in the frame goes, and what the others sent comes
    if (code == PURR_KEEP_RUNNING) code = purr_platform_players_step(headless_frame);
#endif
    if (code == PURR_KEEP_RUNNING && quit_asked) code = 0; // The game quit: the frame it did that in was the last
#ifndef __wasm__
    // A paced run holds each frame as long as a display would: what's left of the frame's length (its made-up
    // one) once its work is done. The time it makes up doesn't change.
    if (headless_run.paced) {
        const double worked = now() - start;
        paced_frames++;
        paced_late += worked > (double)seconds;
        if (worked > paced_longest) paced_longest = worked;
        // (Yielding, not sleeping: a sleep is as coarse as the system's timer, most of a frame on Windows. The
        // thread gives its core to whatever else is ready, a worker first)
        while (now() < start + (double)seconds) purr_yield();
    }
#endif
    return code;
}

#ifdef __wasm__
// The page calls it for every frame, once purr_platform_run starts the loop:
// seconds until the next one, which the page waits.
__attribute__((export_name("purr_web_frame"))) double purr_web_frame(void)
{
    const int code = step();
    if (code != PURR_KEEP_RUNNING) finish(code);
    return frame_due - now();
}
#endif

void purr_platform_run(const purr_frame_fn frame, void *user)
{
    if (!headless) {
        fprintf(stderr, "purr: call purr_platform_open_headless before purr_platform_run\n");
        exit(2);
    }
    run_frame = frame;
    run_user = user;
    frame_start = now();
#ifdef __wasm__
    // Frames on the page's timers. Doesn't return: it unwinds main's stack back to the browser.
    purr_web_run(true);
#else
    uint32_t interactive_steps = 0;
    for (;;) {
        if (headless_run.interactive && headless_frame) {
            if (!interactive_steps) {
                const int steps = purr_script_interactive_wait(headless_frame);
                if (steps <= 0) finish(steps < 0 ? 1 : 0);
                interactive_steps = (uint32_t)steps;
            }
            interactive_steps--;
        }
        const int code = step();
        if (code != PURR_KEEP_RUNNING) finish(code);
    }
#endif
}

int purr_platform_fps(void)
{
    const unsigned count = frames_counted < COUNT_OF(frame_seconds) ? frames_counted : (unsigned)COUNT_OF(frame_seconds);
    float total = 0.0f;
    for (unsigned i = 0; i < count; i++) total += frame_seconds[i];
    return total > 0.0f ? (int)((float)count / total + 0.5f) : 0;
}

// ---------------------------------------------------------------------------
// Devices

// What the devices say is what was made up for a run (script.h), or inside another program's frame what its
// window read (purr/embed.h), which say it the same way.

void purr_platform_embed_frame(const purr_embed_input *input, const purr_float2 screen_size)
{
    embedded = true;
    embedded_input = input ? *input : (purr_embed_input){0};
    if (embedded_input.text_count > PURR_TEXT_MAX) embedded_input.text_count = PURR_TEXT_MAX;
    if (embedded_input.touch_count > PURR_EMBED_TOUCHES) embedded_input.touch_count = PURR_EMBED_TOUCHES;
    embedded_text_at = embedded_touch_at = 0;
    // A size that makes no screen (NaN too) makes the smallest one
    const float width = screen_size.x >= 1.0f && screen_size.x <= 16384.0f ? screen_size.x : 1.0f;
    const float height = screen_size.y >= 1.0f && screen_size.y <= 16384.0f ? screen_size.y : 1.0f;
    screen_width = (int)width;
    screen_height = (int)height;
}

static bool key_held(const purr_key key)
{
    if (embedded) return (embedded_input.keys[key / 8] >> (key % 8) & 1u) != 0;
    return purr_script_key_held(key);
}

// Whether the other program's window saw it go down since the last frame. A run's script latches its own taps
static bool key_pressed(const purr_key key)
{
    return embedded && (embedded_input.keys_pressed[key / 8] >> (key % 8) & 1u) != 0;
}

static void mouse_state(purr_window_mouse *out)
{
    if (embedded) {
        const purr_embed_input *in = &embedded_input;
        *out = (purr_window_mouse){.x = in->mouse_x, .y = in->mouse_y, .wheel_x = in->wheel_x, .wheel_y = in->wheel_y,
                                   .buttons = in->mouse_buttons, .locked = in->mouse_locked,
                                   .moved_x = in->moved_x, .moved_y = in->moved_y};
    } else {
        purr_script_mouse_state(out);
    }
}

static void gamepad_state(purr_window_gamepad *out)
{
    if (embedded) {
        const purr_embed_input *in = &embedded_input;
        *out = (purr_window_gamepad){.connected = in->gamepad, .left_x = in->left_x, .left_y = in->left_y,
                                     .right_x = in->right_x, .right_y = in->right_y, .left_trigger = in->left_trigger,
                                     .right_trigger = in->right_trigger, .buttons = in->gamepad_buttons};
    } else {
        purr_script_gamepad_state(out);
    }
}

static bool touchscreen(void)
{
    return embedded ? embedded_input.touchscreen : purr_script_touchscreen();
}

static bool take_touch(purr_touch_report *out)
{
    if (!embedded) return purr_script_take_touch(out);
    while (embedded_touch_at < embedded_input.touch_count) {
        const purr_embed_touch *t = &embedded_input.touches[embedded_touch_at++];
        if (t->phase > PURR_TOUCH_CANCELED) continue; // Not a phase: left out
        *out = (purr_touch_report){.phase = (purr_touch_phase)t->phase, .source = t->source, .x = t->x, .y = t->y};
        return true;
    }
    return false;
}

static uint32_t take_char(void)
{
    if (embedded) return embedded_text_at < embedded_input.text_count ? embedded_input.text[embedded_text_at++] : 0;
    return purr_script_take_char();
}

static void poll_keyboard(purr_keyboard *k)
{
    for (size_t i = 0; i < COUNT_OF(key_offsets); i++) {
        purr_button *b = BUTTON_AT(k, key_offsets[i]);
        const bool held = key_held((purr_key)i), pressed = key_pressed((purr_key)i);
        if (held || pressed || b->held) purr_button_poll(b, held, pressed); // Most are up, and were
    }
}

// The mouse; true if it was used: it moved or scrolled, or a button went down
// or up.
static bool poll_mouse(purr_mouse *m)
{
    static float last_x, last_y;
    static bool polled;
    purr_window_mouse mouse;
    mouse_state(&mouse);
    // How it moved: where the cursor went or, while another program's window
    // holds the cursor, what the mouse says it moved, as the cursor stays.
    const float dx = mouse.locked ? mouse.moved_x : polled ? mouse.x - last_x : 0.0f;
    const float dy = mouse.locked ? mouse.moved_y : polled ? mouse.y - last_y : 0.0f;
    last_x = mouse.x, last_y = mouse.y;
    polled = true;
    m->locked = mouse.locked;
    // Reported from the top left, y down; Devices follows Unity: from
    // the bottom left, y up.
    m->position = purr_f2(mouse.x, (float)screen_height - mouse.y);
    // Delta and scroll add up until the input is sampled.
    m->delta = purr_f2(m->delta.x + dx, m->delta.y - dy);
    m->scroll = purr_f2(m->scroll.x + mouse.wheel_x, m->scroll.y + mouse.wheel_y);
    m->poll_delta = purr_f2(dx, -dy);
    m->poll_scroll = purr_f2(mouse.wheel_x, mouse.wheel_y);
    bool used = dx != 0.0f || dy != 0.0f || mouse.wheel_x != 0.0f || mouse.wheel_y != 0.0f;
    for (size_t i = 0; i < COUNT_OF(mouse_offsets); i++) {
        purr_button *b = BUTTON_AT(m, mouse_offsets[i]);
        const bool held = (mouse.buttons >> i & 1u) != 0;
        const bool pressed = embedded && (embedded_input.mouse_pressed >> i & 1u) != 0;
        used |= pressed || held != b->held;
        purr_button_poll(b, held, pressed);
    }
    return used;
}

// Fingers on a touchscreen
static void poll_touches(purr_touchscreen *s)
{
    purr_touches_poll(s);
    s->connected = touchscreen();
    purr_touch_report r;
    while (take_touch(&r)) {
        purr_touch_event(s, r.phase, r.source, purr_f2(r.x, (float)screen_height - r.y));
    }
}

static void poll_gamepad(purr_gamepad *g)
{
    purr_window_gamepad pad;
    gamepad_state(&pad);
    g->connected = pad.connected;
    if (pad.connected) {
        g->leftStick = purr_f2(pad.left_x, -pad.left_y);
        g->rightStick = purr_f2(pad.right_x, -pad.right_y);
        g->leftTrigger = pad.left_trigger;
        g->rightTrigger = pad.right_trigger;
    } else {
        g->leftStick = g->rightStick = purr_f2(0.0f, 0.0f);
        g->leftTrigger = g->rightTrigger = 0.0f;
    }
    for (size_t i = 0; i < COUNT_OF(pad_offsets); i++) {
        const bool pressed = embedded && (embedded_input.gamepad_pressed >> i & 1u) != 0;
        purr_button_poll(BUTTON_AT(g, pad_offsets[i]), pad.connected && (pad.buttons >> i & 1u) != 0, pad.connected && pressed);
    }
}

// Characters typed since the last poll, which follow the keyboard layout. A
// poll takes as many as it holds, and leaves the rest for the next.
static void poll_text(purr_typed *text)
{
    text->count = 0;
    while (text->count < PURR_TEXT_MAX) {
        const uint32_t c = take_char();
        if (c == 0) break;
        text->chars[text->count++] = c;
    }
}

bool purr_platform_input(const char *event)
{
    char error[512] = "";
    if (!headless) snprintf(error, sizeof error, "this needs a run opened with purr_platform_open_headless");
    else if (purr_script_event(event, error, sizeof error)) return true;
    fprintf(stderr, "purr: input '%s': %s\n", event, error);
    return false;
}

void purr_platform_poll(purr_devices *devices)
{
    poll_keyboard(&devices->keyboard);
    const bool mouse_used = poll_mouse(&devices->mouse);
    poll_gamepad(&devices->gamepad);
    poll_touches(&devices->touchscreen);
    purr_pointer_poll(devices, mouse_used);
    poll_text(&devices->keyboard.text);
}

purr_float2 purr_platform_screen_size(void)
{
    return purr_f2((float)screen_width, (float)screen_height);
}
