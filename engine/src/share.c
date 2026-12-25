#include "purr/share.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "share_told.h"

// A message is its kind, the edit's number (4 bytes) and a body. From a follower: HELLO (its answer and its tool's
// name), ACCEPT, DECLINE, READY, FAILED (why), GOING (it heard COMMIT) and APPLIED. From the host: WELCOME, ASK, EDIT (the
// simulation, and the bytes unless the tool is the host's own), COMMIT and CANCEL. In a room with no host (below) an
// edit is any machine's, and each says HELLO, ACCEPT, DECLINE, READY and FAILED to every other.
enum {
    SAYS_HELLO = 1, SAYS_WELCOME, SAYS_ASK, SAYS_ACCEPT, SAYS_DECLINE, SAYS_EDIT, SAYS_READY, SAYS_FAILED, SAYS_COMMIT,
    SAYS_GOING, SAYS_APPLIED, SAYS_CANCEL
};

#define HELLO_WITHIN 3.0   // Seconds a machine that came needs to say it has a tool
#define HELLO_MOST 20.0    // ...and a busy one, which a host waits for before it says that it has none
#define BUILT_WITHIN 150.0 // ...every machine to build an edit
#define GOING_WITHIN 10.0  // ...and hear that it goes in
#define APPLIED_WITHIN 30.0
#define GOT_WITHIN 10.0    // ...and a change that isn't sent to be there by itself, before both persons are told
#define MESSAGE_HEAD 5u
#define ROOM_SEAT 63u      // In a room an edit's number has its player's seat in it: two at once differ, and the higher goes
#define EDIT_HEAD (2u * PURR_SHARE_IDENTITY) // The simulation it comes to, and the one it is a change of

typedef enum phase { IDLE, WAITING, GOING, APPLYING, ENDED } phase;

typedef struct other { // Another machine of the match this one hosts
    uint32_t player;
    double since;
    bool here, tool, same, asked, accepted, declined, lost;
    bool sent, ready, going, applied; // Of the edit under way
    // In a room: it was said hello, and the edits it last said it has, or can't take and why
    bool greeted;
    uint32_t ready_of, failed_of;
    char why[256];
} other;

typedef struct told {
    struct told *next;
    purr_share_event event;
    uint32_t size;
    uint8_t bytes[];
} told;

struct purr_share {
    char *machine;
    purr_share_answer before, answer; // As created, and for this match
    purr_session *session;
    uint64_t match; // purr_session_data_generation's
    bool in, server, held, changed, said_hello, asking;
    phase phase;
    uint32_t round;
    double deadline, now;
    char running[PURR_SHARE_IDENTITY + 1u]; // The simulation that runs, as hex
    char coming[PURR_SHARE_IDENTITY + 1u];  // ...and the one of the edit under way
    // The host's: the machines in its match, and the edit they don't have
    other *others;
    uint32_t count, room;
    uint8_t *edit;
    uint32_t edit_size;
    char *waits; // What the edit waits for, as it was said
    // A match with no host: whether this one is, the highest number heard of, and of the edit under way whether it is
    // this machine's, built here, and sent with its bytes (or everyone has to get it by themselves)
    bool rooms, mine, built, sourced, late;
    uint32_t seat, seen;
    uint8_t *later; // An edit of a build that isn't in here yet
    uint32_t later_size, later_of;
    told *first, **last, *given;
};

void purr_share_tell(purr_share *x, const purr_share_event event, const void *bytes, const uint32_t size)
{
    told *t = purr_alloc(sizeof *t + size);
    t->next = NULL;
    t->event = event;
    t->size = size;
    if (size) memcpy(t->bytes, bytes, size);
    *x->last = t;
    x->last = &t->next;
}

static void say(purr_share *x, purr_share_event event, const char *format, ...) __attribute__((format(printf, 3, 4)));

static void say(purr_share *x, const purr_share_event event, const char *format, ...)
{
    char text[1024];
    va_list values;
    va_start(values, format);
    const int n = vsnprintf(text, sizeof text, format, values);
    va_end(values);
    purr_share_tell(x, event, text, n < 0 ? 0u : (size_t)n < sizeof text ? (uint32_t)n : (uint32_t)sizeof text - 1u);
}

// The edit under way is no more, whosever it was
static void dropped(purr_share *x)
{
    purr_share_tell(x, PURR_SHARE_DROP, x->coming, PURR_SHARE_IDENTITY);
}

static bool message_of(const purr_share *x, const uint32_t player, const uint8_t kind, const uint32_t round, const void *body,
                       const uint32_t size)
{
    uint8_t *bytes = malloc((size_t)size + MESSAGE_HEAD);
    if (!bytes) return false;
    bytes[0] = kind;
    memcpy(bytes + 1, &round, 4);
    if (size) memcpy(bytes + MESSAGE_HEAD, body, size);
    const bool sent = purr_session_share_send(x->session, player, bytes, size + MESSAGE_HEAD);
    free(bytes);
    return sent;
}

static bool message(const purr_share *x, const uint32_t player, const uint8_t kind, const void *body, const uint32_t size)
{
    return message_of(x, player, kind, x->round, body, size);
}

static void to_all(const purr_share *x, const uint8_t kind)
{
    for (uint32_t i = 0; i < x->count; i++) {
        if (x->others[i].sent) message(x, x->others[i].player, kind, NULL, 0);
    }
}

static void drop_edit(purr_share *x)
{
    free(x->edit);
    x->edit = NULL;
    x->edit_size = 0;
}

static void drop_waits(purr_share *x)
{
    free(x->waits);
    x->waits = NULL;
}

static void drop_later(purr_share *x)
{
    free(x->later);
    x->later = NULL;
}

static void idle(purr_share *x)
{
    x->phase = IDLE;
    x->mine = x->built = x->sourced = x->late = false;
    for (uint32_t i = 0; i < x->count; i++) x->others[i].sent = false;
}

static void hold(purr_share *x)
{
    if (x->held) return;
    x->held = true;
    char runs[PURR_SHARE_IDENTITY + 1u];
    memcpy(runs, x->running, PURR_SHARE_IDENTITY);
    runs[PURR_SHARE_IDENTITY] = x->rooms ? PURR_SHARE_ROOM : x->server ? PURR_SHARE_HOST : PURR_SHARE_GUEST;
    purr_share_tell(x, PURR_SHARE_HOLD, runs, sizeof runs);
}

// Out of the match, or alone in it again
static void leave(purr_share *x)
{
    if (x->phase != IDLE && x->phase != ENDED) dropped(x);
    if (x->held || !x->in) purr_share_tell(x, PURR_SHARE_RELEASE, NULL, 0); // A page begins again with each build, and can leave before a HOLD
    x->held = x->changed = x->said_hello = x->asking = false;
    idle(x);
    x->answer = x->before;
    x->count = 0;
    x->round = x->seen = 0;
    drop_later(x);
    drop_edit(x);
    drop_waits(x);
}

// The edit under way isn't taken in, and the match stays on the last build everyone has. `said`: the others know.
static void refuse(purr_share *x, const char *why, const bool said)
{
    const bool applying = x->phase == APPLYING;
    if (!said && x->server) to_all(x, SAYS_CANCEL);
    else if (!said) message(x, 0, SAYS_FAILED, why, (uint32_t)strlen(why));
    dropped(x);
    idle(x);
    if (applying) {
        x->phase = ENDED;
        say(x, PURR_SHARE_WARN, "this machine couldn't take the edit in, so it may run other code than the rest of the match: "
            "leave the match and join it again. %s", why);
        return;
    }
    say(x, PURR_SHARE_WARN, "%s edit isn't taken in, and the match plays on with the last build everyone has: %s",
        x->server ? "your" : "the host's", why);
}

// ---- The host ----

static other *with(purr_share *x, const uint32_t player)
{
    for (uint32_t i = 0; i < x->count; i++) if (x->others[i].player == player) return &x->others[i];
    if (x->count == x->room) {
        const uint32_t room = x->room ? x->room * 2u : 8u;
        x->others = purr_realloc(x->others, x->room * sizeof *x->others, room * sizeof *x->others);
        x->room = room;
    }
    other *o = &x->others[x->count++];
    *o = (other){.player = player, .since = x->now};
    return o;
}

static void heard(purr_share *x, const uint32_t player, const uint8_t kind, const uint32_t round, const uint8_t *body,
                  const uint32_t size)
{
    other *o = with(x, player);
    if (kind == SAYS_HELLO) {
        if (!size) return;
        // One that joined again is as one that came: what it was sent went with its connection
        *o = (other){.player = player, .since = o->since, .tool = true,
                     .same = size - 1u == strlen(x->machine) && memcmp(body + 1, x->machine, size - 1u) == 0};
        o->accepted = o->same || body[0] == PURR_SHARE_YES;
        o->declined = !o->accepted && body[0] == PURR_SHARE_NO;
        o->asked = o->accepted || o->declined;
        message(x, player, SAYS_WELCOME, NULL, 0);
    } else if (kind == SAYS_ACCEPT) {
        o->accepted = true;
        o->declined = false;
    } else if (kind == SAYS_DECLINE) {
        o->declined = !o->accepted;
    }
    if (round != x->round || !o->sent) return;
    if (kind == SAYS_READY) o->ready = true;
    if (kind == SAYS_GOING) o->going = true;
    if (kind == SAYS_APPLIED) o->applied = true;
    if (kind != SAYS_FAILED) return;
    if (x->phase == GOING || x->phase == APPLYING) {
        o->lost = o->going = o->applied = true;
    } else if (x->phase == WAITING) {
        char why[512];
        snprintf(why, sizeof why, "Player %u can't take it: %.*s", (unsigned)player, (int)(size < 400u ? size : 400u), (const char *)body);
        drop_edit(x);
        refuse(x, why, false);
    }
}

// A machine whose game no tool runs. In a room it holds up no edit here: it may have the project's builds by itself (a
// second run of the project), and the players' agreement waits for it and says so where it hasn't (purr_session_rebuild).
static bool no_tool(const purr_share *x, const other *o)
{
    return !o->tool && x->now - o->since >= HELLO_WITHIN;
}

// Whether every machine can take the edit: one that wasn't asked yet is, and what it waits for is said once
static bool everyone(purr_share *x)
{
    const bool bytes = x->edit_size > EDIT_HEAD; // None asks nobody: each has to have it by themselves
    char stuck[512] = "", waits[256] = "", unheard[256] = "", line[1024];
    size_t stuck_at = 0, waits_at = 0, unheard_at = 0;
    for (uint32_t i = 0; i < x->count; i++) {
        other *o = &x->others[i];
        if (x->rooms && no_tool(x, o)) continue;
        const char *why = o->lost ? "didn't take the last edit in and has to join again"
            : !o->tool ? "can't take edits (a built game, or one its editor or dev server doesn't run)"
            : o->declined && bytes ? "said no to your edits" : NULL;
        if (why) {
            if (!o->tool && !o->lost && x->now - o->since < HELLO_MOST) { // It may only not have said yet
                if (x->now - o->since < HELLO_WITHIN) return false;
                const int n = snprintf(unheard + unheard_at, sizeof unheard - unheard_at, "%sPlayer %u", unheard_at ? ", " : "", (unsigned)o->player);
                if (n > 0 && (size_t)n < sizeof unheard - unheard_at) unheard_at += (size_t)n;
                else unheard[unheard_at] = '\0';
                continue;
            }
            const int n = snprintf(stuck + stuck_at, sizeof stuck - stuck_at, "%sPlayer %u %s", stuck_at ? "; " : "",
                                   (unsigned)o->player, why);
            if (n > 0 && (size_t)n < sizeof stuck - stuck_at) stuck_at += (size_t)n;
            else stuck[stuck_at] = '\0';
        } else if (!o->accepted && bytes) {
            if (!o->asked) message(x, o->player, SAYS_ASK, NULL, 0);
            o->asked = true;
            const int n = snprintf(waits + waits_at, sizeof waits - waits_at, "%sPlayer %u", waits_at ? ", " : "", (unsigned)o->player);
            if (n > 0 && (size_t)n < sizeof waits - waits_at) waits_at += (size_t)n;
            else waits[waits_at] = '\0';
        }
    }
    if (!stuck_at && !waits_at && !unheard_at) return true;
    if (stuck_at) {
        snprintf(line, sizeof line, "your edit waits and the match plays on without it: %s. The match takes it in once that "
                                    "player leaves. To try it now, start a match without them.", stuck);
    } else if (waits_at) {
        snprintf(line, sizeof line, "waiting for %s to accept your edits", waits);
    } else {
        snprintf(line, sizeof line, "waiting to hear whether %s can take edits", unheard);
    }
    if (x->waits && strcmp(x->waits, line) == 0) return false;
    drop_waits(x);
    x->waits = purr_alloc(strlen(line) + 1u);
    memcpy(x->waits, line, strlen(line) + 1u);
    say(x, stuck_at ? PURR_SHARE_WARN : PURR_SHARE_NOTE, "%s", line);
    return false;
}

static void begin(purr_share *x)
{
    drop_waits(x);
    if (memcmp(x->edit, x->running, PURR_SHARE_IDENTITY) == 0) { // Undone while it waited
        drop_edit(x);
        return;
    }
    x->round++;
    x->phase = WAITING;
    x->deadline = x->now + BUILT_WITHIN;
    memcpy(x->coming, x->edit, PURR_SHARE_IDENTITY);
    for (uint32_t i = 0; i < x->count; i++) {
        other *o = &x->others[i];
        o->sent = message(x, o->player, SAYS_EDIT, x->edit, o->same ? EDIT_HEAD : x->edit_size);
        o->ready = o->going = o->applied = false;
    }
    say(x, PURR_SHARE_NOTE, "sending your edit to the match");
}

static bool all(const purr_share *x, bool (*is)(const other *))
{
    for (uint32_t i = 0; i < x->count; i++) if (!is(&x->others[i])) return false;
    return true;
}

static bool is_ready(const other *o) { return o->sent && o->ready; }
static bool is_going(const other *o) { return !o->sent || o->going; }
static bool is_applied(const other *o) { return !o->sent || o->applied; }
static bool is_sent(const other *o) { return o->sent; }

// Who is in the match now: how many
static uint32_t gather(purr_share *x)
{
    uint32_t few[64], *players = few, count = purr_session_share_peers(x->session, few, 64u);
    if (count > 64u) {
        players = purr_alloc(count * sizeof *players);
        count = purr_session_share_peers(x->session, players, count);
    }
    for (uint32_t i = 0; i < x->count; i++) x->others[i].here = false;
    for (uint32_t i = 0; i < count; i++) with(x, players[i])->here = true;
    if (players != few) free(players);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < x->count; i++) if (x->others[i].here) x->others[kept++] = x->others[i];
    x->count = kept;
    return kept;
}

static void host(purr_share *x)
{
    if (!gather(x)) {
        if (x->held) leave(x); // What the project builds is the match's again, the last edit first
        return;
    }
    hold(x);
    // Someone came with the build the others are about to leave: the edit is sent again, to all of them
    if (x->phase == WAITING && !all(x, is_sent)) {
        to_all(x, SAYS_CANCEL);
        idle(x);
    }
    if (x->phase == IDLE && x->edit && everyone(x)) begin(x);
    if (x->phase == WAITING && all(x, is_ready)) {
        x->phase = GOING;
        x->deadline = x->now + GOING_WITHIN;
        to_all(x, SAYS_COMMIT);
    }
    if (x->phase == GOING && (all(x, is_going) || x->now > x->deadline)) {
        for (uint32_t i = 0; i < x->count; i++) if (!is_going(&x->others[i])) x->others[i].lost = x->others[i].applied = true;
        x->phase = APPLYING;
        x->deadline = x->now + APPLIED_WITHIN;
        x->changed = true;
        purr_share_tell(x, PURR_SHARE_SWAP, x->coming, PURR_SHARE_IDENTITY);
    }
    if (x->phase == APPLYING && memcmp(x->coming, x->running, PURR_SHARE_IDENTITY) == 0) {
        if (x->now > x->deadline) {
            for (uint32_t i = 0; i < x->count; i++) if (!is_applied(&x->others[i])) x->others[i].lost = x->others[i].applied = true;
        }
        if (all(x, is_applied)) idle(x);
    }
}

// ---- A follower ----

// The tool builds an edit: the simulation it comes to and the bytes, without what it is a change of
static void tell_build(purr_share *x, const uint8_t *edit, const uint32_t size)
{
    uint8_t *bytes = purr_alloc(size - PURR_SHARE_IDENTITY);
    memcpy(bytes, edit, PURR_SHARE_IDENTITY);
    memcpy(bytes + PURR_SHARE_IDENTITY, edit + EDIT_HEAD, size - EDIT_HEAD);
    purr_share_tell(x, PURR_SHARE_BUILD, bytes, size - PURR_SHARE_IDENTITY);
    free(bytes);
}

// Somebody has an edit for this machine: its person says whether it runs them, once a match
static void asked(purr_share *x, const uint32_t player)
{
    if (!x->held || x->asking) return;
    if (x->answer == PURR_SHARE_UNASKED) {
        x->asking = true;
        purr_share_tell(x, PURR_SHARE_ASK, NULL, 0);
    } else {
        message(x, player, x->answer == PURR_SHARE_YES ? SAYS_ACCEPT : SAYS_DECLINE, NULL, 0);
    }
}

static void told_by_host(purr_share *x, const uint8_t kind, const uint32_t round, const uint8_t *body, const uint32_t size)
{
    switch (kind) {
    case SAYS_WELCOME:
        hold(x);
        return;
    case SAYS_ASK:
        asked(x, 0);
        return;
    case SAYS_EDIT:
        // With no bytes it is this machine's own tool's build, whoever says so, and its tool knows whether it is
        if (!x->held || x->phase != IDLE || size < EDIT_HEAD || (x->answer != PURR_SHARE_YES && size > EDIT_HEAD)) return;
        x->round = round;
        x->phase = WAITING;
        x->deadline = x->now + BUILT_WITHIN;
        memcpy(x->coming, body, PURR_SHARE_IDENTITY);
        tell_build(x, body, size);
        if (size > EDIT_HEAD) say(x, PURR_SHARE_NOTE, "building the host's edit");
        return;
    default:
        break;
    }
    if (round != x->round) return;
    if (kind == SAYS_COMMIT && x->phase == WAITING) {
        message(x, 0, SAYS_GOING, NULL, 0);
        x->phase = GOING;
        x->deadline = x->now + GOING_WITHIN;
    }
    if (kind == SAYS_CANCEL && (x->phase == WAITING || x->phase == GOING)) {
        dropped(x);
        idle(x);
    }
}

static void follow(purr_share *x)
{
    if (!x->said_hello) {
        const uint32_t name = (uint32_t)strlen(x->machine);
        uint8_t *body = purr_alloc(name + 1u);
        body[0] = (uint8_t)x->answer;
        memcpy(body + 1, x->machine, name);
        x->said_hello = message(x, 0, SAYS_HELLO, body, name + 1u);
        free(body);
    }
    // The host heard that it goes in here, whatever becomes of this program with it (a page's is another after)
    if (x->phase == GOING && !purr_session_share_waits(x->session, 0)) {
        x->phase = APPLYING;
        x->deadline = x->now + APPLIED_WITHIN;
        x->changed = true;
        purr_share_tell(x, PURR_SHARE_SWAP, x->coming, PURR_SHARE_IDENTITY);
    }
}

// ---- A room with no host ----

// Every machine is the same here, and any of them may have an edit. Its number orders it among all: the last to be begun
// wins, and of two begun at once the higher seat's. Whose it is sends it to every other, each says to all whether it has it
// built, and as the last does every tool puts it in: the players then agree on the tick it goes in at by themselves
// (purr_session_rebuild), so nothing here says when. What lost, or was a change of a build that no longer runs, is the
// tool's to make again of what runs then (RUNS, DROP).

static bool same_code(const void *a, const void *b)
{
    return memcmp(a, b, PURR_SHARE_IDENTITY) == 0;
}

static uint32_t player_of(const uint32_t round)
{
    return (round & ROOM_SEAT) + 1u;
}

static void to_tools(const purr_share *x, const uint8_t kind, const uint32_t round, const void *body, const uint32_t size)
{
    for (uint32_t i = 0; i < x->count; i++) if (x->others[i].tool) message_of(x, x->others[i].player, kind, round, body, size);
}

// Its answer, whether it answers one, and its tool's name
static bool say_hello(purr_share *x, const uint32_t player, const bool back)
{
    const uint32_t name = (uint32_t)strlen(x->machine);
    uint8_t body[2u + 128u] = {(uint8_t)x->answer, back};
    memcpy(body + 2, x->machine, name);
    return message_of(x, player, SAYS_HELLO, x->seen, body, name + 2u);
}

// The edit under way is over, with what the others and the person hear of it
static void give_up(purr_share *x, const char *why, const char *whose)
{
    if (x->mine) drop_edit(x);
    dropped(x);
    if (why) say(x, PURR_SHARE_WARN, "%s edit isn't taken in, and the match plays on with the last build everyone has: %s", whose, why);
    idle(x);
}

static void adopt(purr_share *x, const uint32_t round, const uint8_t *body, const uint32_t size)
{
    if (x->phase != IDLE) {
        if (round <= x->round) return;
        dropped(x);
    }
    drop_edit(x); // The tool offers it again once this one is in, or isn't
    drop_waits(x);
    idle(x);
    x->round = round;
    x->phase = WAITING;
    x->sourced = size > EDIT_HEAD;
    x->deadline = x->now + (x->sourced ? BUILT_WITHIN : GOT_WITHIN);
    memcpy(x->coming, body, PURR_SHARE_IDENTITY);
    tell_build(x, body, size);
    if (x->sourced) say(x, PURR_SHARE_NOTE, "building Player %u's edit", (unsigned)player_of(round));
}

static void heard_in_room(purr_share *x, const uint32_t player, const uint8_t kind, const uint32_t round, const uint8_t *body,
                          const uint32_t size)
{
    other *o = with(x, player);
    if (round > x->seen) x->seen = round;
    switch (kind) {
    case SAYS_HELLO: {
        if (size < 2u) return;
        // One that joined again is as one that came. An answer changes nothing of what was said since.
        if (!body[1] || !o->tool) *o = (other){.player = player, .since = o->since, .greeted = true, .tool = true};
        o->same = size - 2u == strlen(x->machine) && memcmp(body + 2, x->machine, size - 2u) == 0;
        o->accepted = o->accepted || o->same || body[0] == PURR_SHARE_YES;
        o->declined = !o->accepted && body[0] == PURR_SHARE_NO;
        o->asked = o->asked || o->accepted || o->declined;
        if (body[1]) return;
        say_hello(x, player, true);
        if (x->phase != IDLE && x->built) message(x, player, SAYS_READY, NULL, 0);
        return;
    }
    case SAYS_ASK:
        asked(x, player);
        return;
    case SAYS_ACCEPT:
        o->accepted = true;
        o->declined = false;
        return;
    case SAYS_DECLINE:
        o->accepted = o->same;
        o->declined = !o->same;
        return;
    case SAYS_EDIT:
        // With no bytes it is this machine's own tool's build, or one it has to get by itself: its tool knows whether it has
        if (size < EDIT_HEAD || (x->answer != PURR_SHARE_YES && size > EDIT_HEAD) || (x->later && round < x->later_of)) return;
        drop_later(x);
        x->later = purr_alloc(size);
        memcpy(x->later, body, size);
        x->later_size = size;
        x->later_of = round;
        return;
    case SAYS_READY:
        o->ready_of = round;
        return;
    case SAYS_FAILED:
        o->failed_of = round;
        snprintf(o->why, sizeof o->why, "%.*s", (int)(size < sizeof o->why ? size : sizeof o->why - 1u), (const char *)body);
        return;
    case SAYS_CANCEL:
        if (x->later && x->later_of == round) drop_later(x);
        if (x->phase != IDLE && x->round == round && !x->mine) give_up(x, NULL, NULL);
        return;
    default:
        return;
    }
}

static void begin_in_room(purr_share *x)
{
    drop_waits(x);
    if (same_code(x->edit, x->running)) { // Undone while it waited
        drop_edit(x);
        return;
    }
    x->round = x->seen = ((x->seen / (ROOM_SEAT + 1u)) + 1u) * (ROOM_SEAT + 1u) + x->seat;
    x->phase = WAITING;
    x->mine = x->built = true;
    x->sourced = x->edit_size > EDIT_HEAD;
    x->deadline = x->now + (x->sourced ? BUILT_WITHIN : GOT_WITHIN);
    memcpy(x->coming, x->edit, PURR_SHARE_IDENTITY);
    if (x->sourced) say(x, PURR_SHARE_NOTE, "sending your edit to the match");
}

// Another build went in: at one tick on every machine, whoever made it
static void ran(purr_share *x)
{
    if (x->phase != IDLE && !same_code(x->coming, x->running)) dropped(x);
    idle(x);
    drop_edit(x);
    drop_waits(x);
    purr_share_tell(x, PURR_SHARE_RUNS, x->running, PURR_SHARE_IDENTITY);
}

static void in_room(purr_share *x)
{
    if (!gather(x)) {
        if (x->held) leave(x);
        return;
    }
    hold(x);
    for (uint32_t i = 0; i < x->count; i++) {
        other *o = &x->others[i];
        // It came again without its tool
        if (o->tool && !purr_session_share_reaches(x->session, o->player)) *o = (other){.player = o->player, .since = x->now, .here = true};
        if (!o->greeted) o->greeted = say_hello(x, o->player, false);
    }
    if (x->later && same_code(x->later + PURR_SHARE_IDENTITY, x->running)) {
        uint8_t *edit = x->later;
        x->later = NULL;
        adopt(x, x->later_of, edit, x->later_size);
        free(edit);
    }
    if (x->phase == IDLE && x->edit && everyone(x)) begin_in_room(x);
    if (x->phase == IDLE) return;

    for (uint32_t i = 0; i < x->count; i++) {
        const other *o = &x->others[i];
        if (o->failed_of != x->round) continue;
        char why[320];
        snprintf(why, sizeof why, "Player %u can't take it: %s", (unsigned)o->player, o->why);
        give_up(x, x->mine ? why : NULL, "your");
        return;
    }
    bool sent = true, ready = x->built;
    for (uint32_t i = 0; i < x->count; i++) {
        const other *o = &x->others[i];
        if (no_tool(x, o)) continue;
        sent = sent && o->sent;
        // Whose it is has it
        ready = ready && o->tool && (o->ready_of == x->round || o->player == player_of(x->round));
    }
    if (x->mine && !sent && everyone(x)) { // To those who came since, too
        for (uint32_t i = 0; i < x->count; i++) {
            other *o = &x->others[i];
            if (o->sent || no_tool(x, o)) continue;
            o->sent = message(x, o->player, SAYS_EDIT, x->edit, o->same ? EDIT_HEAD : x->edit_size);
        }
    }
    if (x->phase != WAITING) return;
    if (ready) {
        x->phase = APPLYING;
        purr_share_tell(x, PURR_SHARE_SWAP, x->coming, PURR_SHARE_IDENTITY);
        return;
    }
    if (x->now < x->deadline || x->late) return;
    if (x->sourced) {
        static const char slow[] = "it took too long: change something and save to try again";
        char whose[32];
        snprintf(whose, sizeof whose, "Player %u's", (unsigned)player_of(x->round));
        if (x->mine) to_tools(x, SAYS_CANCEL, x->round, NULL, 0);
        else if (!x->built) to_tools(x, SAYS_FAILED, x->round, slow, sizeof slow - 1u);
        give_up(x, x->mine || !x->built ? slow : NULL, x->mine ? "your" : whose);
        return;
    }
    x->late = true;
    if (x->mine) {
        char who[256] = "";
        size_t at = 0;
        for (uint32_t i = 0; i < x->count && at < sizeof who - 16u; i++) {
            if (x->others[i].ready_of == x->round || no_tool(x, &x->others[i])) continue;
            at += (size_t)snprintf(who + at, sizeof who - at, "%sPlayer %u", at ? ", " : "", (unsigned)x->others[i].player);
        }
        say(x, PURR_SHARE_WARN, "your change waits and the match plays on without it: only code inside methods is sent to the others, "
            "and %s didn't get it yet. Give them the change (a commit they pull), and it goes in for everyone at once.", who);
    } else if (!x->built) {
        say(x, PURR_SHARE_WARN, "Player %u changed more of the game than code inside methods, which isn't sent. Get their change (pull "
            "it), and it goes in for everyone at once. Until then the match plays on without it.", (unsigned)player_of(x->round));
    }
}

static bool offer_in_room(purr_share *x, const uint8_t *bytes)
{
    // Someone else has the same: it is built here, then
    if (x->phase != IDLE && !x->mine && same_code(bytes, x->coming)) {
        drop_edit(x);
        if (x->phase == WAITING && !x->built) {
            x->built = true;
            to_tools(x, SAYS_READY, x->round, NULL, 0);
        }
        return true;
    }
    bool stuck = false; // Every tool put it in, and a machine without one may never have it
    for (uint32_t i = 0; i < x->count; i++) stuck = stuck || no_tool(x, &x->others[i]);
    stuck = stuck && x->phase == APPLYING && x->mine && !same_code(bytes, x->running);
    if ((x->phase != WAITING && !stuck) || same_code(bytes, x->coming)) return true;
    // This machine's last save takes the place of the one before, and of a change the others may never get by themselves.
    // One that they are building goes in first.
    if (x->mine) to_tools(x, SAYS_CANCEL, x->round, NULL, 0);
    else if (x->sourced) return true;
    else dropped(x);
    idle(x);
    return true;
}

// ---- Both ----

purr_share *purr_share_create(const char *machine, const purr_share_answer answer)
{
    purr_share *x = purr_alloc_zeroed(1, sizeof *x);
    const size_t size = strlen(machine);
    const size_t kept = size < 128u ? size : 128u;
    x->machine = purr_alloc_zeroed(kept + 1u, 1);
    memcpy(x->machine, machine, kept);
    x->before = x->answer = answer;
    x->in = true; // One that's already over by its first update is told as any is
    x->match = UINT64_MAX;
    x->last = &x->first;
    return x;
}

void purr_share_free(purr_share *x)
{
    if (!x) return;
    while (x->first) {
        told *t = x->first;
        x->first = t->next;
        free(t);
    }
    free(x->given);
    free(x->machine);
    free(x->others);
    drop_edit(x);
    drop_later(x);
    drop_waits(x);
    free(x);
}

void purr_share_update(purr_share *x, purr_session *s, const double now)
{
    x->now = now;
    x->session = s;
    purr_session_share(s, true);
    const purr_session_status status = purr_session_status_of(s);
    if (status.client.state == PURR_SESSION_OFFLINE) {
        if (!x->in) return;
        char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
        if (purr_session_migrating(s, code, key)) return;
        x->in = false;
        leave(x);
        return;
    }
    if (status.client.state != PURR_SESSION_CONNECTED) return;
    const uint64_t match = purr_session_data_generation(s);
    x->rooms = purr_session_hostless(s);
    if (!x->in || match != x->match) {
        // A match that changed hands goes on with the edits the machines in it took, which the new host's project
        // doesn't have: no more are shared in it, and it isn't given the project's builds either
        if (x->in && x->changed) {
            if (x->phase != IDLE && x->phase != ENDED) dropped(x);
            idle(x);
            x->phase = ENDED;
            say(x, PURR_SHARE_NOTE, "the match changed hosts: edits are shared again in the next match");
        } else if (x->in) {
            leave(x);
        }
        x->in = true;
        x->match = match;
        x->server = status.server;
        x->seat = (status.client.player.id - 1u) & ROOM_SEAT;
    }
    if (!x->held || x->rooms) { // What runs changes by itself until then, and in a room as the players agree on it
        const uint8_t *simulation = purr_game_simulation(purr_session_game(s));
        char now_runs[PURR_SHARE_IDENTITY + 1u];
        for (uint32_t i = 0; i < PURR_SHARE_IDENTITY / 2u; i++) snprintf(now_runs + i * 2u, 3, "%02x", simulation[i]);
        const bool changes = x->held && !same_code(now_runs, x->running);
        memcpy(x->running, now_runs, sizeof x->running);
        if (changes) ran(x);
    }
    uint32_t player, size;
    const uint8_t *bytes;
    while ((bytes = purr_session_share_next(s, &player, &size)) != NULL) {
        if (size < MESSAGE_HEAD || x->phase == ENDED) continue;
        uint32_t round;
        memcpy(&round, bytes + 1, 4);
        if (x->rooms) heard_in_room(x, player, bytes[0], round, bytes + MESSAGE_HEAD, size - MESSAGE_HEAD);
        else if (x->server) heard(x, player, bytes[0], round, bytes + MESSAGE_HEAD, size - MESSAGE_HEAD);
        else told_by_host(x, bytes[0], round, bytes + MESSAGE_HEAD, size - MESSAGE_HEAD);
    }
    if (x->phase == ENDED) return;
    if (x->rooms) {
        in_room(x);
        return;
    }
    if (x->server) host(x);
    else follow(x);
    if (x->phase == IDLE || x->phase == ENDED || now < x->deadline) return;
    if (x->server && x->phase == APPLYING && memcmp(x->coming, x->running, PURR_SHARE_IDENTITY) == 0) return; // Only another is late
    if (x->server) drop_edit(x);
    refuse(x, "it took too long: change something and save to try again", false);
}

bool purr_share_say(purr_share *x, const purr_share_word word, const uint8_t *bytes, const uint32_t size)
{
    switch (word) {
    case PURR_SHARE_ACCEPT:
    case PURR_SHARE_DECLINE:
        x->answer = word == PURR_SHARE_ACCEPT ? PURR_SHARE_YES : PURR_SHARE_NO;
        x->asking = false;
        if (x->in && x->held && x->rooms) to_tools(x, word == PURR_SHARE_ACCEPT ? SAYS_ACCEPT : SAYS_DECLINE, x->seen, NULL, 0);
        else if (x->in && x->held && !x->server) message(x, 0, word == PURR_SHARE_ACCEPT ? SAYS_ACCEPT : SAYS_DECLINE, NULL, 0);
        return true;
    case PURR_SHARE_OFFER: {
        if (!x->held || !(x->server || x->rooms) || x->phase == ENDED || size < EDIT_HEAD
            || memcmp(bytes + PURR_SHARE_IDENTITY, x->running, PURR_SHARE_IDENTITY) != 0) return false;
        if (size > PURR_SHARE_BYTES - MESSAGE_HEAD) {
            say(x, PURR_SHARE_WARN, "your edit is too large to send: %u MB, and an edit goes up to %u MB", (unsigned)(size >> 20),
                (unsigned)(PURR_SHARE_BYTES >> 20));
            return false;
        }
        uint8_t *copy = purr_alloc(size);
        memcpy(copy, bytes, size);
        drop_edit(x);
        x->edit = copy;
        x->edit_size = size;
        drop_waits(x);
        if (x->rooms) return offer_in_room(x, bytes);
        // One saved again while the others still build the last: they build this one
        if (x->phase == WAITING && memcmp(x->edit, x->coming, PURR_SHARE_IDENTITY) != 0) {
            to_all(x, SAYS_CANCEL);
            idle(x);
        }
        return true;
    }
    case PURR_SHARE_READY:
        if (x->server || x->mine || x->phase != WAITING || size != PURR_SHARE_IDENTITY || memcmp(bytes, x->coming, size) != 0) return false;
        if (x->rooms) {
            x->built = true;
            to_tools(x, SAYS_READY, x->round, NULL, 0);
            return true;
        }
        message(x, 0, SAYS_READY, NULL, 0);
        return true;
    case PURR_SHARE_FAILED: {
        if (x->phase == IDLE || x->phase == ENDED) return false;
        char why[512];
        snprintf(why, sizeof why, "%.*s", (int)(size < 500u ? size : 500u), (const char *)bytes);
        if (x->rooms) {
            char whose[32];
            snprintf(whose, sizeof whose, "Player %u's", (unsigned)player_of(x->round));
            to_tools(x, SAYS_FAILED, x->round, why, (uint32_t)strlen(why));
            give_up(x, why, x->mine ? "your" : whose);
            return true;
        }
        if (x->server) drop_edit(x);
        refuse(x, why, false);
        return true;
    }
    case PURR_SHARE_APPLIED:
        if (x->rooms) return true; // It is in as the session runs it
        if (x->phase != APPLYING) return false;
        memcpy(x->running, x->coming, PURR_SHARE_IDENTITY);
        if (x->server) {
            // One offered since is another edit, and goes next
            if (x->edit && memcmp(x->edit, x->running, PURR_SHARE_IDENTITY) == 0) drop_edit(x);
        } else {
            message(x, 0, SAYS_APPLIED, NULL, 0);
            idle(x);
        }
        return true;
    }
    return false;
}

purr_share_event purr_share_next(purr_share *x, const uint8_t **bytes, uint32_t *size)
{
    free(x->given);
    x->given = x->first;
    if (!x->given) return (purr_share_event)0;
    x->first = x->given->next;
    if (!x->first) x->last = &x->first;
    *bytes = x->given->bytes;
    *size = x->given->size;
    return x->given->event;
}
