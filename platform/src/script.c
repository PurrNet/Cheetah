// Made-up input for a run, and scripts of it (see script.h).
//
// A script is a text file, a line an event: the frame it happens at, counted
// from 1, then what happens. Lines are in the order of their frames. A blank
// line, or one that starts with #, says nothing.
//
//     120 key d down                 a key, by its name in purr/devices.h: goes down...
//     180 key d up                   ...and up
//     200 key enter                  ...or neither: a tap, down for this frame and up at the next
//     210 mouse 640 360              the mouse goes to a place, in logical pixels from the top left
//     211 button left down           its buttons: left, right, middle, back, forward (down, up, or a click)
//     220 move 40 -8                 the mouse moves by so much from where it is, y down
//     230 scroll 0 -1                its wheel turns, y positive away from the user
//     260 text K7QF2M                characters typed, to the line's end
//     300 touch 1 down 100 200       a finger, by a number of the script's: touches a place...
//     310 touch 1 move 140 200       ...moves...
//     320 touch 1 up                 ...and lifts, there or where it was
//     330 pad buttonSouth down       a gamepad's buttons, by name (dpad.up and the like too)
//     331 pad leftStick 0.5 1        ...its sticks, from -1 to 1, y up...
//     332 pad rightTrigger 1         ...and its triggers, from 0 to 1
//     350 get Player.health          the state a name asks for is printed, once the frame ran (purr_inspect_get)
//     400 checkpoint save boss       the match is saved under a name, or gone on from (load, force-load)
//     480 sleep                      the machine sleeps and wakes: it leaves a match others can be in
//     500 quit                       the run ends once this frame ran, with exit code 0
//
// What a line does at a frame is in the devices at that frame's poll, as a
// player's input since the frame before would be.
//
// In a run of several players (players.h) every player's process reads the
// one script, and a line says whose it is after its frame:
//
//     120 player 2 key d down        the second player's key
//     130 key a down                 with none said, input is the first player's
//     350 player 2 get Player        the match as the second player's machine has it
//     420 player 2 leave             the player leaves its match, as Session.Leave does...
//     430 player 3 drop              ...or goes silent both ways, as a phone that went away...
//     480 player 3 rejoin            ...and joins what it joined again, as the same player
//     490 player 2 sleep             ...or the player's machine sleeps
//     500 quit                       the run's end is every player's, so it takes none

#include "script.h"

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/checkpoint.h"
#include "purr/debug.h"
#include "purr/net.h"
#include "purr/page.h"
#include "purr/platform.h"
#include "players.h"
#include "own_file.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

// Keys and buttons by the names purr/devices.h has them under, in its order,
// which is purr_key's and purr_pad_button's (input.h).
#define NAME(name) #name,
#define DPAD_NAME(name) "dpad." #name,
static const char *const key_names[] = {PURR_KEYBOARD_KEYS(NAME)};
static const char *const mouse_names[] = {PURR_MOUSE_BUTTONS(NAME)};
static const char *const pad_names[] = {PURR_GAMEPAD_BUTTONS(NAME) PURR_DPAD_BUTTONS(DPAD_NAME)};
static const char *const stick_names[] = {PURR_GAMEPAD_STICKS(NAME)};
static const char *const trigger_names[] = {PURR_GAMEPAD_TRIGGERS(NAME)};
#undef NAME
#undef DPAD_NAME

_Static_assert(COUNT_OF(key_names) == PURR_KEY_COUNT && COUNT_OF(pad_names) == PURR_PAD_COUNT,
               "a name for every key and gamepad button");

// ---------------------------------------------------------------------------
// The devices, as platform.c asks them (see input.h)

static struct {
    // Held, and pressed since last asked: a tap between two frames reads as held for one
    bool keys_held[PURR_KEY_COUNT], keys_tapped[PURR_KEY_COUNT];
    uint32_t mouse_held, mouse_tapped;
    float x, y; // Where events last put the mouse: outside the screen until one does
    float wheel_x, wheel_y;
    purr_window_gamepad pad;
    uint32_t pad_tapped;
    uint32_t typed[1024]; // Characters not yet taken: more than fit are dropped
    uint32_t typed_start, typed_count;
    purr_touch_report touches[64]; // Touch events not yet taken, the same
    uint32_t touch_start, touch_count;
    struct {
        uint32_t source;
        float x, y;
        bool down;
    } fingers[PURR_TOUCHES]; // Where each finger that touches is, for one that lifts without saying where
    // There's one from the run's start where its script has a finger (a phone's is there before it's touched), or
    // once a line typed into an interactive run touches
    bool touchscreen;
} made = {.x = -1.0f, .y = -1.0f};

bool purr_script_key_held(const purr_key key)
{
    const bool held = made.keys_held[key] || made.keys_tapped[key];
    made.keys_tapped[key] = false;
    return held;
}

void purr_script_mouse_state(purr_window_mouse *out)
{
    // Nothing holds a run's cursor (`locked`): where it is says how it moved
    *out = (purr_window_mouse){
        .x = made.x,
        .y = made.y,
        .wheel_x = made.wheel_x,
        .wheel_y = made.wheel_y,
        .buttons = made.mouse_held | made.mouse_tapped,
    };
    made.wheel_x = made.wheel_y = 0.0f;
    made.mouse_tapped = 0;
}

void purr_script_gamepad_state(purr_window_gamepad *out)
{
    *out = made.pad;
    out->buttons |= made.pad_tapped;
    made.pad_tapped = 0;
}

bool purr_script_touchscreen(void)
{
    return made.touchscreen;
}

bool purr_script_take_touch(purr_touch_report *report)
{
    if (made.touch_count == 0) return false;
    *report = made.touches[made.touch_start];
    made.touch_start = (made.touch_start + 1u) % COUNT_OF(made.touches);
    made.touch_count--;
    return true;
}

uint32_t purr_script_take_char(void)
{
    if (made.typed_count == 0) return 0;
    const uint32_t c = made.typed[made.typed_start];
    made.typed_start = (made.typed_start + 1u) % COUNT_OF(made.typed);
    made.typed_count--;
    return c;
}

// ---------------------------------------------------------------------------
// Events

typedef enum event_kind {
    EVENT_KEY,
    EVENT_BUTTON,
    EVENT_MOUSE,
    EVENT_MOVE,
    EVENT_SCROLL,
    EVENT_TEXT,
    EVENT_TOUCH,
    EVENT_PAD_BUTTON,
    EVENT_PAD_STICK,
    EVENT_PAD_TRIGGER,
    // A script's own, from here on: not input
    EVENT_GET, // `get Player.health`, answered by the host once its frame ran: the first player's, with none said
    EVENT_CHECKPOINT, // `checkpoint save|load|force-load <name>`, which the host carries out once its frame ran
    EVENT_QUIT,
    EVENT_SLEEP, // The machine slept (purr_platform_slept): a player's, in a run of several
    EVENT_LEAVE, // A player's match, in a run of several
    EVENT_DROP,
    EVENT_REJOIN,
} event_kind;

// Checkpoints a script asked for, which the host carries out (purr_platform_checkpoint_asked)
#define CHECKPOINTS_ASKED 8u
static struct {
    uint32_t way;
    char name[PURR_CHECKPOINT_NAME];
} checkpoints_asked[CHECKPOINTS_ASKED];
static uint32_t checkpoints_start, checkpoints_count;

static void checkpoint_ask(const uint32_t way, const char *name)
{
    if (checkpoints_count == CHECKPOINTS_ASKED) {
        fprintf(stderr, "purr: more than %u checkpoint lines at once; '%s' is ignored\n", (unsigned)CHECKPOINTS_ASKED, name);
        return;
    }
    const uint32_t at = (checkpoints_start + checkpoints_count++) % CHECKPOINTS_ASKED;
    checkpoints_asked[at].way = way;
    snprintf(checkpoints_asked[at].name, sizeof checkpoints_asked[at].name, "%s", name);
}

bool purr_platform_checkpoint_asked(uint32_t *way, char *name, const size_t size)
{
    if (!checkpoints_count) return false;
    *way = checkpoints_asked[checkpoints_start].way;
    snprintf(name, size, "%s", checkpoints_asked[checkpoints_start].name);
    checkpoints_start = (checkpoints_start + 1u) % CHECKPOINTS_ASKED;
    checkpoints_count--;
    return true;
}

// What a key or button does: a tap is down for a frame, and up at the next.
enum { PRESS_DOWN, PRESS_UP, PRESS_TAP };

typedef struct event {
    uint32_t frame, line; // A script's: when it happens, and where the file says so
    uint32_t player;      // ...and whose it is in a run of several players, from 1: 0 when the line doesn't say
    event_kind kind;
    uint32_t which; // The key, button, stick, trigger or finger
    uint32_t press; // PRESS_*, or a touch's purr_touch_phase
    bool placed;    // A touch that says where
    float x, y;
    char *text; // What's typed, or a checkpoint's name
    char *source; // An interactive event's original line, for replay after it runs
} event;

static void mouse_by(const float dx, const float dy)
{
    made.x += dx, made.y += dy;
}

static void finger_event(const event *e)
{
    int slot = -1;
    for (int i = 0; i < PURR_TOUCHES; i++) {
        if (made.fingers[i].down && made.fingers[i].source == e->which) slot = i;
    }
    if (e->press == PURR_TOUCH_BEGAN) {
        if (slot >= 0) return; // It touches already
        for (int i = 0; i < PURR_TOUCHES && slot < 0; i++) {
            if (!made.fingers[i].down) slot = i;
        }
        if (slot < 0) return; // More fingers than a touchscreen follows
        made.fingers[slot].source = e->which;
        made.fingers[slot].down = true;
        made.touchscreen = true;
    }
    if (slot < 0) return; // A finger that never touched can't move or lift
    if (e->placed) made.fingers[slot].x = e->x, made.fingers[slot].y = e->y;
    if (e->press == PURR_TOUCH_ENDED) made.fingers[slot].down = false;
    if (made.touch_count == COUNT_OF(made.touches)) return;
    made.touches[(made.touch_start + made.touch_count++) % COUNT_OF(made.touches)] =
        (purr_touch_report){(purr_touch_phase)e->press, e->which, made.fingers[slot].x, made.fingers[slot].y};
}

// The next character of UTF-8 text, moving `*text` past it: 0 at its end, U+FFFD for bytes that are no character.
static uint32_t utf8_next(const char **text)
{
    const unsigned char *s = (const unsigned char *)*text;
    const uint32_t first = s[0];
    if (first == 0) return 0;
    *text += 1;
    if (first < 0x80u) return first;
    const int more = (first & 0xE0u) == 0xC0u ? 1 : (first & 0xF0u) == 0xE0u ? 2 : (first & 0xF8u) == 0xF0u ? 3 : 0;
    if (more == 0) return 0xFFFDu;
    uint32_t c = first & (0x3Fu >> more);
    for (int i = 1; i <= more; i++) {
        if ((s[i] & 0xC0u) != 0x80u) return 0xFFFDu; // Cut short, by the text's end too
        c = c << 6 | (s[i] & 0x3Fu);
    }
    *text += more;
    return c ? c : 0xFFFDu;
}

// An event of input, into the devices.
static void apply(const event *e)
{
    const uint32_t bit = 1u << (e->which & 31u);
    switch (e->kind) {
    case EVENT_KEY:
        if (e->press != PRESS_UP) made.keys_tapped[e->which] = true;
        made.keys_held[e->which] = e->press == PRESS_DOWN;
        break;
    case EVENT_BUTTON:
        if (e->press != PRESS_UP) made.mouse_tapped |= bit;
        made.mouse_held = e->press == PRESS_DOWN ? made.mouse_held | bit : made.mouse_held & ~bit;
        break;
    case EVENT_MOUSE:
        mouse_by(e->x - made.x, e->y - made.y);
        break;
    case EVENT_MOVE:
        mouse_by(e->x, e->y);
        break;
    case EVENT_SCROLL:
        made.wheel_x += e->x, made.wheel_y += e->y;
        break;
    case EVENT_TEXT: {
        const char *text = e->text;
        for (uint32_t c; (c = utf8_next(&text)) != 0;) {
            if (c < 32u || c == 127u || made.typed_count == COUNT_OF(made.typed)) continue; // As a paste: no tabs
            made.typed[(made.typed_start + made.typed_count++) % COUNT_OF(made.typed)] = c;
        }
        break;
    }
    case EVENT_TOUCH:
        finger_event(e);
        break;
    case EVENT_PAD_BUTTON:
        made.pad.connected = true;
        if (e->press != PRESS_UP) made.pad_tapped |= bit;
        made.pad.buttons = e->press == PRESS_DOWN ? made.pad.buttons | bit : made.pad.buttons & ~bit;
        break;
    case EVENT_PAD_STICK: // A stick's y is said down, as gamepads say it
        made.pad.connected = true;
        if (e->which == 0) made.pad.left_x = e->x, made.pad.left_y = -e->y;
        else made.pad.right_x = e->x, made.pad.right_y = -e->y;
        break;
    case EVENT_PAD_TRIGGER:
        made.pad.connected = true;
        if (e->which == 0) made.pad.left_trigger = e->x;
        else made.pad.right_trigger = e->x;
        break;
    case EVENT_SLEEP:
        purr_platform_pretend_sleep();
        break;
    case EVENT_LEAVE:
        purr_platform_players_leave();
        break;
    case EVENT_DROP:
        purr_platform_players_drop();
        break;
    case EVENT_REJOIN:
        purr_platform_players_rejoin();
        break;
    case EVENT_GET:
    case EVENT_CHECKPOINT:
    case EVENT_QUIT:
        break;
    }
}

// ---------------------------------------------------------------------------
// Reading an event

static bool fail(char *error, const size_t size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    if (error && size) vsnprintf(error, size, format, args);
    va_end(args);
    return false;
}

static bool blank(const char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// The next word of `*at` into `out`, moving past it; false at the text's end.
// A word longer than `out` holds is cut, which makes it no name or number.
static bool word(const char **at, char *out, const size_t size)
{
    const char *p = *at;
    while (blank(*p)) p++;
    size_t n = 0;
    for (; *p && !blank(*p); p++) {
        if (n + 1 < size) out[n++] = *p;
    }
    out[n] = '\0';
    *at = p;
    return n > 0;
}

// What's left of `at`, without the blanks around it, as memory of its own.
static char *rest(const char *at)
{
    while (blank(*at)) at++;
    size_t n = strlen(at);
    while (n && blank(at[n - 1])) n--;
    char *out = purr_alloc(n + 1);
    memcpy(out, at, n);
    out[n] = '\0';
    return out;
}

static bool number(const char *text, float *out)
{
    char *end = NULL;
    const double v = strtod(text, &end);
    if (end == text || *end || !isfinite(v) || fabs(v) > 1e9) return false;
    *out = (float)v;
    return true;
}

static bool whole(const char *text, uint32_t *out)
{
    char *end = NULL;
    if (text[0] < '0' || text[0] > '9') return false;
    const unsigned long v = strtoul(text, &end, 10);
    if (*end || v > 1000000000ul) return false;
    *out = (uint32_t)v;
    return true;
}

static int find(const char *const *names, const size_t count, const char *name)
{
    for (size_t i = 0; i < count; i++) {
        if (strcmp(names[i], name) == 0) return (int)i;
    }
    return -1;
}

static char lower(const char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

// Whether `name` has `part` in it, whatever the case; all of it, for `whole`.
static bool has(const char *name, const char *part, const bool all)
{
    const size_t n = strlen(part);
    for (const char *from = name; *from; from++) {
        size_t i = 0;
        while (i < n && from[i] && lower(from[i]) == lower(part[i])) i++;
        if (i == n && (!all || (from == name && !from[n]))) return true;
        if (all) break;
    }
    return false;
}

// The name that was probably meant by `name`, which is none of `names`: the
// one that only differs by its case, or else the first with it inside
// ("shift" for leftShift, "1" for digit1); NULL if none.
static const char *meant(const char *const *names, const size_t count, const char *name)
{
    if (!name[0]) return NULL;
    for (size_t i = 0; i < count; i++) {
        if (has(names[i], name, true)) return names[i];
    }
    for (size_t i = 0; i < count; i++) {
        if (has(names[i], name, false)) return names[i];
    }
    return NULL;
}

// Why `name` isn't one of `names`, which are `what`s: with the one that was
// probably meant, or else `like`, what such names look like.
static bool no_such(char *error, const size_t size, const char *what, const char *name, const char *const *names,
                    const size_t count, const char *like)
{
    const char *guess = meant(names, count, name);
    if (guess) return fail(error, size, "there's no %s named '%s'; did you mean '%s'?", what, name, guess);
    return fail(error, size, "there's no %s named '%s'; %s", what, name, like);
}

// Nothing more on the line.
static bool ended(const char **at, char *error, const size_t size)
{
    char more[32];
    if (!word(at, more, sizeof more)) return true;
    return fail(error, size, "unexpected '%s' at the end of the line", more);
}

// `down`, `up`, or the line's end for a tap, after a key's or a button's name.
static bool press_of(const char **at, uint32_t *press, char *error, const size_t size)
{
    char how[32];
    if (!word(at, how, sizeof how)) {
        *press = PRESS_TAP;
        return true;
    }
    if (strcmp(how, "down") == 0) *press = PRESS_DOWN;
    else if (strcmp(how, "up") == 0) *press = PRESS_UP;
    else return fail(error, size, "'%s' isn't `down` or `up`; leave it out for a tap", how);
    return ended(at, error, size);
}

// Two numbers, then the line's end.
static bool pair(const char **at, event *e, const char *usage, char *error, const size_t size)
{
    char a[64], b[64];
    if (!word(at, a, sizeof a) || !word(at, b, sizeof b) || !number(a, &e->x) || !number(b, &e->y)) {
        return fail(error, size, "%s", usage);
    }
    return ended(at, error, size);
}

// An event from `text`, a script's line after its frame. False, with why in
// `error`. `e->text` is memory of the event's own.
static bool parse(const char *text, event *e, char *error, const size_t size)
{
    const char *at = text;
    char verb[32], name[64];
    if (!word(&at, verb, sizeof verb)) return fail(error, size, "add an event after the frame, like `key space down`");
    if (strcmp(verb, "key") == 0) {
        e->kind = EVENT_KEY;
        if (!word(&at, name, sizeof name)) return fail(error, size, "`key` needs a key's name, like `key space down`");
        const int key = find(key_names, COUNT_OF(key_names), name);
        if (key < 0) {
            return no_such(error, size, "key", name, key_names, COUNT_OF(key_names),
                           "use a name from Devices, like w, space, enter, leftShift, upArrow or digit1");
        }
        e->which = (uint32_t)key;
        return press_of(&at, &e->press, error, size);
    }
    if (strcmp(verb, "button") == 0) {
        e->kind = EVENT_BUTTON;
        if (!word(&at, name, sizeof name)) return fail(error, size, "`button` needs a mouse button's name, like `button left down`");
        const int button = find(mouse_names, COUNT_OF(mouse_names), name);
        if (button < 0) {
            return no_such(error, size, "mouse button", name, mouse_names, COUNT_OF(mouse_names),
                           "use left, right, middle, back or forward");
        }
        e->which = (uint32_t)button;
        return press_of(&at, &e->press, error, size);
    }
    if (strcmp(verb, "mouse") == 0) {
        e->kind = EVENT_MOUSE;
        return pair(&at, e, "`mouse` needs a position in pixels from the top left, like `mouse 640 360`", error, size);
    }
    if (strcmp(verb, "move") == 0) {
        e->kind = EVENT_MOVE;
        return pair(&at, e, "`move` needs a distance in pixels, right and down, like `move 40 -8`", error, size);
    }
    if (strcmp(verb, "scroll") == 0) {
        e->kind = EVENT_SCROLL;
        return pair(&at, e, "`scroll` needs how far the wheel turns, sideways and up, like `scroll 0 -1`", error, size);
    }
    if (strcmp(verb, "text") == 0) {
        e->kind = EVENT_TEXT;
        e->text = rest(at);
        if (!e->text[0]) return fail(error, size, "`text` needs the characters to type, like `text K7QF2M`");
        return true;
    }
    if (strcmp(verb, "touch") == 0) {
        static const char usage[] = "`touch` needs a finger's number and `down`, `move` or `up`, like `touch 1 down 100 200` or `touch 1 up`";
        char how[32];
        e->kind = EVENT_TOUCH;
        if (!word(&at, name, sizeof name) || !whole(name, &e->which) || !word(&at, how, sizeof how)) return fail(error, size, "%s", usage);
        if (strcmp(how, "down") == 0) e->press = PURR_TOUCH_BEGAN;
        else if (strcmp(how, "move") == 0) e->press = PURR_TOUCH_MOVED;
        else if (strcmp(how, "up") == 0) e->press = PURR_TOUCH_ENDED;
        else return fail(error, size, "'%s' isn't `down`, `move` or `up`", how);
        const char *where = at;
        if (e->press == PURR_TOUCH_ENDED && !word(&where, name, sizeof name)) return true; // It lifts where it was
        e->placed = true;
        return pair(&at, e, usage, error, size);
    }
    if (strcmp(verb, "pad") == 0) {
        if (!word(&at, name, sizeof name)) return fail(error, size, "`pad` needs the name of a gamepad button, stick or trigger, like `pad buttonSouth down`");
        int which = find(pad_names, COUNT_OF(pad_names), name);
        if (which >= 0) {
            e->kind = EVENT_PAD_BUTTON;
            e->which = (uint32_t)which;
            return press_of(&at, &e->press, error, size);
        }
        if ((which = find(stick_names, COUNT_OF(stick_names), name)) >= 0) {
            e->kind = EVENT_PAD_STICK;
            e->which = (uint32_t)which;
            return pair(&at, e, "a stick needs a position from -1 to 1, right and up, like `pad leftStick 0.5 1`", error, size);
        }
        if ((which = find(trigger_names, COUNT_OF(trigger_names), name)) >= 0) {
            char value[64];
            e->kind = EVENT_PAD_TRIGGER;
            e->which = (uint32_t)which;
            if (!word(&at, value, sizeof value) || !number(value, &e->x)) {
                return fail(error, size, "a trigger needs a value from 0 to 1, like `pad rightTrigger 1`");
            }
            return ended(&at, error, size);
        }
        const char *guess = meant(pad_names, COUNT_OF(pad_names), name);
        if (!guess) guess = meant(stick_names, COUNT_OF(stick_names), name);
        if (!guess) guess = meant(trigger_names, COUNT_OF(trigger_names), name);
        if (guess) return fail(error, size, "a gamepad has no '%s'; did you mean '%s'?", name, guess);
        return fail(error, size, "a gamepad has no '%s'; use a name from Devices, like buttonSouth, dpad.up, leftStick or "
                                 "rightTrigger", name);
    }
    if (strcmp(verb, "get") == 0) {
        char asked[256];
        e->kind = EVENT_GET;
        word(&at, asked, sizeof asked); // None: the host's answer says what there is
        if (!ended(&at, error, size)) return false;
        e->text = rest(asked);
        return true;
    }
    if (strcmp(verb, "checkpoint") == 0) {
        static const char *const ways[] = {"save", "load", "force-load"};
        const char *usage = "use `checkpoint save boss-fight`, `checkpoint load boss-fight`, or `checkpoint force-load "
                            "boss-fight` to load what it can of an old one";
        if (!word(&at, name, sizeof name)) return fail(error, size, "%s", usage);
        const int way = find(ways, COUNT_OF(ways), name);
        if (way < 0) return fail(error, size, "'%s' isn't save, load or force-load; %s", name, usage);
        e->kind = EVENT_CHECKPOINT;
        e->which = (uint32_t)way;
        e->text = rest(at);
        char why[200];
        if (!purr_checkpoint_name_ok(e->text, why, sizeof why)) return fail(error, size, "%s", why);
        return true;
    }
    if (strcmp(verb, "quit") == 0) {
        e->kind = EVENT_QUIT;
        return ended(&at, error, size);
    }
    if (strcmp(verb, "sleep") == 0) {
        e->kind = EVENT_SLEEP;
        return ended(&at, error, size);
    }
    if (strcmp(verb, "leave") == 0 || strcmp(verb, "drop") == 0 || strcmp(verb, "rejoin") == 0) {
        e->kind = verb[0] == 'l' ? EVENT_LEAVE : verb[0] == 'd' ? EVENT_DROP : EVENT_REJOIN;
        return ended(&at, error, size);
    }
    return fail(error, size, "'%s' isn't an event; use key, button, mouse, move, scroll, text, touch, pad, get, checkpoint, "
                             "sleep, leave, drop, rejoin or quit",
                verb);
}

bool purr_script_event(const char *text, char *error, const size_t error_size)
{
    event e = {0};
    bool ok = parse(text, &e, error, error_size);
    if (ok && e.kind >= EVENT_GET) {
        ok = fail(error, error_size, "`get`, `checkpoint`, `quit`, `sleep`, `leave`, `drop` and `rejoin` only work in a script");
    }
    if (ok) apply(&e);
    free(e.text);
    return ok;
}

// ---------------------------------------------------------------------------
// A script

static struct {
    event *events; // In the order of their frames
    uint32_t count, capacity;
    uint32_t next_input; // The first whose frame hasn't started
    uint32_t next_ran; // The first whose frame hasn't ended
    bool quits;
} script;

static bool interactive;
static FILE *replay;
static bool replay_failed;

static purr_get_fn answers;

void purr_platform_on_get(const purr_get_fn get)
{
    answers = get;
}

// What `name` asks for as frame `frame` left it, into `out`: false with why there
static bool get(const uint32_t frame, const char *name, purr_writer *out)
{
    if (answers) return answers(frame, name, out);
    static const char none[] = "this program doesn't answer `get`; run the game with purr run";
    purr_write_bytes(out, none, (uint32_t)(sizeof none - 1u));
    return false;
}

static bool first_player(void)
{
    return purr_platform_player() <= 1u;
}

static bool for_player(const event *e)
{
    const uint32_t own = purr_platform_player() ? purr_platform_player() : 1u;
    return e->kind == EVENT_QUIT || (e->player ? e->player == own : e->kind >= EVENT_CHECKPOINT || own == 1u);
}

static void replay_line(const char *line)
{
    if (replay && (fprintf(replay, "%s\n", line) < 0 || fflush(replay) != 0)) replay_failed = true;
}

// `player <n>` after a line's frame, which says whose the line is in a run of
// several players: moves `*at` past it, and leaves `*player` 0 for a line
// with none. False, with why in `error`, for a player the run doesn't have.
static bool player_of(const char **at, uint32_t *player, char *error, const size_t size)
{
    const char *p = *at;
    char first[32], number[32];
    if (!word(&p, first, sizeof first) || strcmp(first, "player") != 0) return true;
    const uint32_t players = purr_platform_players() ? purr_platform_players() : 1u;
    if (!word(&p, number, sizeof number) || !whole(number, player) || *player == 0) {
        return fail(error, size, "`player` needs a player's number, counted from 1, and an event, like `player 2 key d down`");
    }
    if (*player > players && players == 1u) {
        return fail(error, size, "there's no player %u in a run of one; add --players %u for a run of %u", (unsigned)*player,
                    (unsigned)*player, (unsigned)*player);
    }
    if (*player > players) {
        return fail(error, size, "there's no player %u in this run of %u players (--players %u)", (unsigned)*player,
                    (unsigned)players, (unsigned)players);
    }
    *at = p;
    return true;
}

bool purr_script_load(const char *path)
{
    FILE *file = fopen(path, "rb" PURR_OWN_FILE);
    if (!file) {
        fprintf(stderr, "purr: can't read the script %s: %s\n", path, strerror(errno));
        return false;
    }
    size_t size = 0, capacity = 4096;
    char *text = purr_alloc(capacity);
    for (size_t got; (got = fread(text + size, 1, capacity - size - 1, file)) > 0;) {
        size += got;
        if (size + 1 == capacity) {
            text = purr_realloc(text, capacity, capacity * 2);
            capacity *= 2;
        }
    }
    fclose(file);
    text[size] = '\0';

    bool ok = true;
    uint32_t line = 0, last = 0;
    char *at = text;
    if (size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) at += 3; // A byte order mark, which some editors start files with
    while (*at && ok) {
        char *end = strchr(at, '\n');
        char *next = end ? end + 1 : at + strlen(at);
        if (end) *end = '\0';
        line++;
        const char *p = at;
        at = next;
        while (blank(*p)) p++;
        if (!*p || *p == '#') continue;

        char first[32], error[512] = "";
        event e = {.line = line};
        word(&p, first, sizeof first);
        if (!whole(first, &e.frame) || e.frame == 0) {
            snprintf(error, sizeof error, "a line starts with a frame counted from 1, like `120 key d down`, but '%s' isn't one", first);
        } else if (e.frame < last) {
            snprintf(error, sizeof error, "frame %u comes after frame %u; put the lines in order of their frames",
                     (unsigned)e.frame, (unsigned)last);
        } else if (player_of(&p, &e.player, error, sizeof error) && parse(p, &e, error, sizeof error)) {
            if (e.kind == EVENT_QUIT && e.player) {
                snprintf(error, sizeof error, "`quit` ends the run for every player, so remove the player before it");
            }
            const char *const match_verbs[] = {"leave", "drop", "rejoin"};
            const char *verb = e.kind >= EVENT_LEAVE ? match_verbs[e.kind - EVENT_LEAVE] : NULL;
            if (verb && purr_platform_players() < 2u) {
                snprintf(error, sizeof error, "`%s` needs --players 2 or more",
                         verb);
            } else if (verb && !e.player) {
                snprintf(error, sizeof error, "`%s` needs a player before it, like `%u player 2 %s`", verb,
                         (unsigned)e.frame, verb);
            } else if (e.kind == EVENT_SLEEP && purr_platform_players() > 1u && !e.player) {
                snprintf(error, sizeof error, "`sleep` needs a player before it when there are several, like `%u player 2 sleep`", (unsigned)e.frame);
            }
        }
        if (error[0]) {
            fprintf(stderr, "purr: %s:%u: %s\n", path, (unsigned)line, error);
            free(e.text);
            ok = false;
            break;
        }
        last = e.frame;
        // In a run of several players, each one's process keeps its own lines: input is the first's unless
        // the line says whose
        const uint32_t own = purr_platform_player() ? purr_platform_player() : 1u;
        if (e.kind != EVENT_QUIT && (e.player ? e.player != own : e.kind < EVENT_CHECKPOINT && own != 1u)) {
            free(e.text);
            continue;
        }
        if (e.kind == EVENT_QUIT) script.quits = true;
        if (e.kind == EVENT_TOUCH) made.touchscreen = true; // A phone's: connected from the start, not from its first touch
        if (script.count == script.capacity) {
            const uint32_t grown = script.capacity ? script.capacity * 2u : 64u;
            script.events = purr_realloc(script.events, script.capacity * sizeof(event), grown * sizeof(event));
            script.capacity = grown;
        }
        script.events[script.count++] = e;
    }
    free(text);
    return ok;
}

bool purr_script_quits(void)
{
    return script.quits;
}

void purr_script_input(const uint32_t frame)
{
    while (script.next_input < script.count && script.events[script.next_input].frame <= frame) {
        const event *e = &script.events[script.next_input++];
        if (e->source) replay_line(e->source);
        if (for_player(e)) apply(e);
    }
}

int purr_script_ran(const uint32_t frame)
{
    bool quit = false, refused = false;
    for (; script.next_ran < script.count && script.events[script.next_ran].frame <= frame; script.next_ran++) {
        const event *e = &script.events[script.next_ran];
        if (!for_player(e)) continue;
        if (e->kind == EVENT_QUIT) quit = true;
        // The first player's, whose process runs the match
        if (e->kind == EVENT_CHECKPOINT && first_player()) checkpoint_ask(e->which, e->text);
        if (e->kind != EVENT_GET) continue;
        purr_writer said = {.grows = true};
        if (get(frame, e->text, &said)) {
            purr_debug_answer((const char *)said.data, said.size);
        } else { // A script that asks for what isn't there is wrong, and its run ends saying so
            char whose[32] = "";
            if (purr_platform_players() > 1u) snprintf(whose, sizeof whose, "player %u: ", (unsigned)purr_platform_player());
            purr_debug_print("purr: %sframe %u: get: %.*s\n", whose, (unsigned)frame, (int)said.size, (const char *)said.data);
            refused = !interactive;
        }
        free(said.data);
    }
    if (interactive && script.next_ran) {
        const uint32_t n = script.next_ran;
        for (uint32_t i = 0; i < n; i++) {
            free(script.events[i].text);
            free(script.events[i].source);
        }
        script.count -= n;
        memmove(script.events, script.events + n, script.count * sizeof(event));
        script.next_input -= n;
        script.next_ran = 0;
    }
    return replay_failed ? 1 : refused ? 2 : quit ? 0 : PURR_KEEP_RUNNING;
}

bool purr_script_interactive_open(const char *path)
{
    interactive = true;
    if (!first_player()) return true;
    replay = fopen(path, "wb" PURR_OWN_FILE);
    if (!replay) {
        fprintf(stderr, "purr: --interactive: can't write replay %s: %s\n", path, strerror(errno));
        return false;
    }
    replay_line("# Interactive play; replay with the same seed and players.");
    return !replay_failed;
}

// Parse an interactive event using the same grammar as a script. The numbered
// form queues it; a checkpoint without a frame is the current frame's.
// So is a `get`'s, whose name goes in `*asked` (free it) and whose player in `*from`: every process reads the line, and
// that player's answers it.
static bool interactive_event(const char *line, const uint32_t frame, char **asked, uint32_t *from, char *error,
                              const size_t error_size)
{
    const char *p = line;
    char number[32];
    event e = {0};
    word(&p, number, sizeof number);
    const bool numbered = whole(number, &e.frame);
    if (!numbered) {
        e.frame = frame;
        p = line;
    }
    bool ok = player_of(&p, &e.player, error, error_size) && parse(p, &e, error, error_size);
    if (ok && numbered && (e.frame <= frame || e.frame > 1000000000u)) {
        ok = fail(error, error_size, "that frame has passed or is too large; use one from %u to 1000000000", (unsigned)(frame + 1u));
    }
    if (ok && (e.kind == EVENT_QUIT || (!numbered && e.kind != EVENT_CHECKPOINT && e.kind != EVENT_GET))) {
        ok = fail(error, error_size, "use `<frame> <event>` to queue input, `get <class>.<field>`, `checkpoint save <name>` or "
                                     "`checkpoint load <name>`, "
                                     "or `quit` to end");
    }
    if (ok && e.kind >= EVENT_LEAVE && (purr_platform_players() < 2u || !e.player)) {
        ok = fail(error, error_size, "leave, drop and rejoin need --players 2 or more and `player <n>` before the event");
    }
    if (ok && e.kind == EVENT_SLEEP && purr_platform_players() > 1u && !e.player) {
        ok = fail(error, error_size, "sleep needs `player <n>` before it in a run of several players");
    }
    if (ok && numbered && script.count >= 65536u) {
        ok = fail(error, error_size, "the queue is full (65536 events); step the game before adding more");
    }
    if (!ok) {
        free(e.text);
        return false;
    }
    if (!numbered && e.kind == EVENT_GET) { // Nothing of the match changes by it, so a replay is the same without it
        *asked = e.text;
        *from = e.player ? e.player : 1u;
        return true;
    }
    if (!numbered && e.kind == EVENT_CHECKPOINT) {
        // Before the next frame: a save has the match as the frame that ran left it
        if (first_player()) checkpoint_ask(e.which, e.text);
        if (first_player()) {
            char said[512];
            snprintf(said, sizeof said, "%u %s", (unsigned)frame, line); // In a replay, once the frame it followed ran
            replay_line(said);
        }
        free(e.text);
        return true;
    }
    const size_t length = strlen(line) + 1u;
    e.source = purr_alloc(length);
    memcpy(e.source, line, length);
    if (script.count == script.capacity) {
        const uint32_t grown = script.capacity ? script.capacity * 2u : 64u;
        script.events = purr_realloc(script.events, script.capacity * sizeof(event), grown * sizeof(event));
        script.capacity = grown;
    }
    uint32_t at = script.count;
    // Stable insertion: an agent can add an earlier action to a future plan.
    while (at && script.events[at - 1u].frame > e.frame) {
        script.events[at] = script.events[at - 1u];
        at--;
    }
    script.events[at] = e;
    script.count++;
    return true;
}

// Answers a `get` typed: player `from`'s process does, and the first's prints it. False when the run lost a player.
static bool interactive_get(char *name, const uint32_t from, const uint32_t frame)
{
    const uint32_t own = purr_platform_player() ? purr_platform_player() : 1u;
    purr_writer said = {.grows = true};
    bool ok = own != from || get(frame, name, &said);
    free(name);
    purr_write_u8(&said, 0);
    if (said.size >= PURR_ANSWER_MOST) { // Another process's answer has to fit what the players send each other
        ok = false;
        said.size = 0;
        static const char most[] = "that is over 64 MiB; ask for one field";
        purr_write_bytes(&said, most, (uint32_t)sizeof most);
    }
    char *answer = first_player() && from != own ? purr_alloc(PURR_ANSWER_MOST) : NULL;
    const bool connected = purr_platform_players_control_done(&ok, (const char *)said.data, from, answer,
                                                              answer ? PURR_ANSWER_MOST : 0u);
    if (connected && first_player()) {
        const char *text = answer ? answer : (const char *)said.data;
        if (ok) printf("%spurr: interactive ok %u\n", text, (unsigned)frame);
        else printf("purr: interactive error %s\n", text);
        fflush(stdout);
    }
    free(answer);
    free(said.data);
    return connected;
}

int purr_script_interactive_wait(const uint32_t frame)
{
    if (first_player()) {
        printf("purr: interactive ready %u\n", (unsigned)frame);
        fflush(stdout);
    }
    for (;;) {
        char line[4096] = "", error[512] = "";
        if (first_player()) {
            if (!fgets(line, sizeof line, stdin)) {
                if (ferror(stdin)) return -1;
                memcpy(line, "quit", 5);
            } else if (!strchr(line, '\n') && !feof(stdin)) {
                int c;
                while ((c = fgetc(stdin)) != '\n' && c != EOF) { }
                puts("purr: interactive error command is too long (4094 bytes maximum)");
                fflush(stdout);
                continue;
            }
            line[strcspn(line, "\r\n")] = '\0';
        }
        if (!purr_platform_players_control(line, sizeof line)) return -1;
        const char *p = line;
        char verb[32], number[32];
        word(&p, verb, sizeof verb);
        uint32_t steps = 0, from = 1;
        bool quit = false;
        char *asked = NULL;
        if (!verb[0] || verb[0] == '#') {
            // Empty lines and comments are accepted, as in script files.
        } else if (strcmp(verb, "quit") == 0) {
            quit = !word(&p, number, sizeof number);
            if (!quit) snprintf(error, sizeof error, "quit takes no arguments");
        } else if (strcmp(verb, "step") == 0) {
            if (!word(&p, number, sizeof number) || !whole(number, &steps) || !steps || steps > 1000000u ||
                steps > 1000000000u - frame || word(&p, number, sizeof number)) {
                steps = 0;
                snprintf(error, sizeof error, "step takes 1 to 1000000 frames, ending at frame 1000000000 or earlier");
            }
        } else if (strcmp(verb, "status") == 0) {
            if (word(&p, number, sizeof number)) snprintf(error, sizeof error, "status takes no arguments");
        } else if (strcmp(verb, "clear") == 0) {
            if (word(&p, number, sizeof number)) snprintf(error, sizeof error, "clear takes no arguments");
            else {
                for (uint32_t i = 0; i < script.count; i++) {
                    free(script.events[i].text);
                    free(script.events[i].source);
                }
                script.count = script.next_input = script.next_ran = 0;
            }
        } else {
            interactive_event(line, frame, &asked, &from, error, sizeof error);
        }
        bool ok = !error[0] && !replay_failed;
        if (asked) {
            if (!interactive_get(asked, from, frame)) return -1;
            continue;
        }
        if (!purr_platform_players_control_done(&ok, error[0] ? error : NULL, 1u, NULL, 0) || replay_failed) return -1;
        if (!ok && !error[0]) snprintf(error, sizeof error, "command failed for another player; see stderr");
        if (quit) return 0;
        if (steps) return (int)steps;
        if (first_player()) {
            if (error[0]) printf("purr: interactive error %s\n", error);
            else printf("purr: interactive ok %u\n", (unsigned)frame);
            fflush(stdout);
        }
    }
}

bool purr_script_interactive_close(const uint32_t frame)
{
    if (!replay) return !replay_failed;
    if (fprintf(replay, "%u quit\n", (unsigned)(frame ? frame : 1u)) < 0) replay_failed = true;
    if (fclose(replay) != 0) replay_failed = true;
    replay = NULL;
    if (replay_failed) fprintf(stderr, "purr: couldn't write the interactive replay\n");
    return !replay_failed;
}
