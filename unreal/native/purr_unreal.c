// purr_unreal.h

#include "purr_unreal.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "get_purr.h"
#include "purr/devices.h"
#include "purr/embed_load.h"
#include "purr/embed_shown.h"
#include "purr/sha256.h"
#include "purr/text.h"

enum { ARGUMENTS_MOST = 7, REGION_BYTES = 128, ROOM_BYTES = 16 };

// The last frame's rows of a type first asked for since it was written (purr_embed_view_more), kept until the next
typedef struct late {
    uint8_t *bytes;
    purr_view_packet packet;
} late;

struct purr_unreal_match {
    purr_embed *embed;
    char *argv[ARGUMENTS_MOST + 1]; // The embed reads these until it's destroyed
    char region[REGION_BYTES], room[ROOM_BYTES];
    purr_view_schema *schema; // Of the build the last packet came from
    purr_view_packet packet;
    purr_view_index columns; // `packet`'s
    purr_shown *showing;
    uint32_t place, place_at[3]; // The type Transform, and where its position, rotation and scale are
    purr_view_event_iter events;
    purr_view_command_builder sending;
    bool shown; // `packet` is the last frame's
    // What's read of the match, a bit for each type: what's shown of it once it was said (`follow`), and what was asked for
    // by name since. All that the frames after carry; until then they carry everything
    uint64_t *read, *carried; // `carried`: what `packet` has, with what came late
    uint32_t words;
    uint64_t *asked;     // `read` and `whole` as the frame on its way was asked for
    bool asked_whole;
    bool running;        // One is (frame_begin): the packet in hand is the one before it, and nothing is read late of it
    bool said, unsaid, whole; // `unsaid`: `read` has more than the embed knows. `whole`: `packet` has every type
    late *late;
    uint32_t late_count, late_room;
    uint32_t *later; // The places of the packet's events that the next one has again
    uint32_t later_count, later_room;
    char error[512];
};

static struct {
    purr_embed_api api;
    char *folder; // What's loaded came from here
    const purr_host_game *game; // A packaged game's (purr_embed_load_shipped). NULL in the editor, whose embed loads each new build itself
    bool running;
} process;

_Static_assert(PURR_NETWORK_ADDRESS_BYTES <= 256 && PURR_REGION_BYTES <= 64 && PURR_MESSAGE_BYTES <= 256,
               "purr_unreal_status holds a room, its region and a message");

static void drop_late(purr_unreal_match *m)
{
    while (m->late_count) free(m->late[--m->late_count].bytes);
}

static void close_match(purr_unreal_match *m)
{
    if (!m) return;
    drop_late(m);
    free(m->late);
    free(m->later);
    free(m->read);
    free(m->carried);
    free(m->asked);
    purr_view_cmd_free(&m->sending);
    purr_shown_free(m->showing);
    purr_view_index_free(&m->columns);
    purr_view_schema_free(m->schema);
    process.api.destroy(m->embed);
    process.running = false;
    free(m);
}

static purr_unreal_match *open_match(const char *folder, const char *project_key, const purr_unreal_hosting hosting, const char *region,
                                     const char *room, char *why, const uint32_t capacity)
{
    if (process.running) {
        snprintf(why, capacity, "A match is already running. Close it before starting another.");
        return NULL;
    }
    if (process.folder && strcmp(process.folder, folder) != 0) { // Another level's. The last one stays loaded, closed
        free(process.folder);
        process.folder = NULL;
    }
    if (!process.folder) {
        static const char build[] = "Build it by pressing Play in the editor, or package the project again.";
        if (!purr_embed_load(folder, build, &process.api, why, capacity)
            || !purr_embed_load_shipped(folder, build, &process.api, &process.game, why, capacity)) return NULL;
        const size_t bytes = strlen(folder) + 1;
        process.folder = malloc(bytes);
        if (process.folder) memcpy(process.folder, folder, bytes);
    }
    purr_unreal_match *m = calloc(1, sizeof *m);
    if (!m) {
        snprintf(why, capacity, "Out of memory.");
        return NULL;
    }
    static char program[] = "unreal", hosts[] = "--hosting", in[] = "--region", as[] = "--room";
    static char kinds[][10] = {[PURR_UNREAL_PLAYER] = "player", [PURR_UNREAL_CONSENSUS] = "consensus",
                               [PURR_UNREAL_DEDICATED] = "dedicated", [PURR_UNREAL_SINGLE] = "single"};
    if (region) snprintf(m->region, sizeof m->region, "%s", region);
    if (room) snprintf(m->room, sizeof m->room, "%s", room);
    int argc = 0;
    m->argv[argc++] = program;
    m->argv[argc++] = hosts; // Each is said: the embed's own default is Consensus
    m->argv[argc++] = kinds[(size_t)hosting < sizeof kinds / sizeof kinds[0] ? hosting : PURR_UNREAL_CONSENSUS];
    if (hosting == PURR_UNREAL_CONSENSUS && m->region[0]) {
        m->argv[argc++] = in;
        m->argv[argc++] = m->region;
    }
    if (m->room[0]) {
        m->argv[argc++] = as;
        m->argv[argc++] = m->room;
    }
    uint8_t *pack = NULL; // The host keeps a copy
    size_t pack_size = 0;
    if (process.folder && process.game && !purr_embed_read_pack(process.folder, "Package the project again.", &pack, &pack_size, why, capacity)) {
        free(m);
        return NULL;
    }
    const purr_embed_desc desc = {
        .argc = argc, .argv = m->argv, .library_dir = process.game ? NULL : process.folder,
        .game = process.game, .pack = pack, .pack_size = pack_size,
        .project_key = project_key && project_key[0] ? project_key : NULL,
        .start_held = true, // Each says what it opens in first, where that isn't its build's level
        .editor = !process.game, // A packaged game has its own linked in
    };
    m->embed = process.folder ? process.api.create(&desc) : NULL;
    free(pack);
    if (!m->embed) {
        const char *problems = process.api.problems(NULL);
        snprintf(why, capacity, "%s", problems[0] ? problems : "The game didn't start, and gave no reason. Build it again.");
        free(m);
        return NULL;
    }
    process.running = true;
    return m;
}

static int key(const char *name)
{
#define PURR_UNREAL_KEY(k) #k,
    static const char *const names[] = {PURR_KEYBOARD_KEYS(PURR_UNREAL_KEY)};
#undef PURR_UNREAL_KEY
    for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++)
        if (strcmp(names[i], name) == 0) return i;
    return -1;
}

static void take_input(const purr_unreal_input *from, purr_embed_input *to)
{
    memset(to, 0, sizeof *to);
    if (!from) return;
    memcpy(to->keys, from->keys, sizeof to->keys);
    memcpy(to->keys_pressed, from->keys_pressed, sizeof to->keys_pressed);
    to->mouse_x = from->mouse_x;
    to->mouse_y = from->mouse_y;
    to->wheel_x = from->wheel_x;
    to->wheel_y = from->wheel_y;
    to->moved_x = from->moved_x;
    to->moved_y = from->moved_y;
    to->mouse_buttons = from->mouse_buttons;
    to->mouse_pressed = from->mouse_pressed;
    to->mouse_locked = from->mouse_locked != 0;
    to->gamepad = from->gamepad != 0;
    to->touchscreen = from->touchscreen != 0;
    to->left_x = from->left_x;
    to->left_y = -from->left_y; // The embed's is down, as gamepads report it
    to->right_x = from->right_x;
    to->right_y = -from->right_y;
    to->left_trigger = from->left_trigger;
    to->right_trigger = from->right_trigger;
    to->gamepad_buttons = from->gamepad_buttons;
    to->gamepad_pressed = from->gamepad_pressed;
    _Static_assert(sizeof from->text == sizeof to->text, "a frame's typed text fits the embed's");
    to->text_count = from->text_count < PURR_TEXT_MAX ? from->text_count : PURR_TEXT_MAX;
    memcpy(to->text, from->text, to->text_count * sizeof to->text[0]);
    _Static_assert(PURR_UNREAL_TOUCHES * 3 <= PURR_EMBED_TOUCHES, "each finger's touch, movement and lift fit a frame");
    for (uint32_t i = 0; i < PURR_UNREAL_TOUCHES; i++) {
        const purr_unreal_touch *t = &from->touches[i];
        const bool said[] = {t->began != 0, t->moved != 0, t->ended != 0};
        const uint32_t phases[] = {PURR_TOUCH_BEGAN, PURR_TOUCH_MOVED, PURR_TOUCH_ENDED};
        for (int k = 0; k < 3; k++)
            if (said[k]) to->touches[to->touch_count++] = (purr_embed_touch){.phase = phases[k], .source = i, .x = t->x, .y = t->y};
    }
}

// The game's shape, where what's had is another build's, `hash`. False where the game gives none, or it can't be read
static bool learn(purr_unreal_match *m, const uint64_t hash)
{
    if (m->schema && m->schema->hash == hash) return true;
    uint32_t size = 0;
    const char *json = process.api.schema(m->embed, &size);
    purr_view_schema_free(m->schema);
    m->schema = json ? purr_view_schema_parse(json, size, m->error, sizeof m->error) : NULL;
    if (!m->schema) return false;
    static const char *const parts[] = {"localPosition", "localRotation", "localScale"};
    static const uint32_t sizes[] = {sizeof(float[3]), sizeof(float[4]), sizeof(float[3])};
    const purr_view_type *place = purr_view_schema_find_type_kind(m->schema, "Transform", PURR_VIEW_TYPE_COMPONENT);
    m->place = place ? place->id : PURR_UNREAL_NONE;
    for (int i = 0; i < 3; i++) {
        const purr_view_field *f = place ? purr_view_type_find_field(place, parts[i], NULL) : NULL;
        if (!f || f->size != sizes[i] || f->offset > place->size - f->size) m->place = PURR_UNREAL_NONE;
        else m->place_at[i] = f->offset;
    }
    free(m->read);
    free(m->carried);
    free(m->asked);
    m->words = m->schema->type_count / 64 + 1;
    m->read = calloc(m->words, sizeof *m->read);
    m->carried = calloc(m->words, sizeof *m->carried);
    m->asked = calloc(m->words, sizeof *m->asked);
    m->said = m->unsaid = false;
    if (m->read && m->carried && m->asked && purr_view_index_learn(&m->columns, m->schema->type_count)) return true;
    snprintf(m->error, sizeof m->error, "Out of memory");
    purr_view_schema_free(m->schema);
    m->schema = NULL;
    return false;
}

// What a frame's packet is to carry, said before it runs
static void ask(purr_unreal_match *m)
{
    if (m->said && m->unsaid) process.api.view_want(m->embed, m->read, m->schema->type_count, NULL, NULL, 0);
    m->unsaid = m->unsaid && !m->said;
    m->asked_whole = !m->said;
    if (m->schema) memcpy(m->asked, m->read, m->words * sizeof *m->asked);
    if (m->later_count) process.api.hear_again(m->embed, m->later, m->later_count);
    m->later_count = 0;
}

static void drop_frame(purr_unreal_match *m)
{
    m->shown = false;
    purr_view_index_open(&m->columns, NULL);
    drop_late(m);
    m->error[0] = '\0';
}

// What the frame that ran shows
static bool show_frame(purr_unreal_match *m)
{
    uint32_t size = 0;
    const uint8_t *bytes = process.api.view(m->embed, &size);
    if (!bytes) return true; // Nothing to show yet
    if (!purr_shown_open(m->showing, &m->packet, bytes, size, m->error, sizeof m->error)) return false;
    if (!learn(m, m->packet.game_hash)) return false;
    m->whole = m->asked_whole || !m->said; // Another build's first has everything
    memcpy(m->carried, m->asked, m->words * sizeof *m->carried);
    purr_view_event_iter_begin(&m->events, &m->packet);
    purr_view_index_open(&m->columns, &m->packet);
    m->shown = true;
    return true;
}

static bool frame(purr_unreal_match *m, const float seconds, const float width, const float height,
                  const purr_unreal_input *input)
{
    purr_embed_input in;
    take_input(input, &in);
    drop_frame(m);
    ask(m);
    process.api.frame(m->embed, seconds, &in, width, height);
    m->running = false;
    return show_frame(m);
}

static bool frame_begin(purr_unreal_match *m, const float seconds, const float width, const float height,
                        const purr_unreal_input *input)
{
    purr_embed_input in;
    take_input(input, &in);
    ask(m);
    return m->running = process.api.frame_begin(m->embed, seconds, &in, width, height);
}

static purr_unreal_ready frame_ready(purr_unreal_match *m, const bool wait)
{
    if (!m->running) return PURR_UNREAL_SHOWN;
    if (!process.api.frame_ready(m->embed, wait)) return PURR_UNREAL_RUNNING;
    m->running = false;
    drop_frame(m);
    return show_frame(m) ? PURR_UNREAL_SHOWN : PURR_UNREAL_UNREADABLE;
}

static uint32_t request(purr_unreal_match *m, const purr_unreal_ask ask, const char *text, const uint32_t number)
{
    static const purr_session_request_kind kinds[] = {
        [PURR_UNREAL_OPEN] = PURR_REQUEST_OPEN, [PURR_UNREAL_CLOSE] = PURR_REQUEST_CLOSE,
        [PURR_UNREAL_JOIN] = PURR_REQUEST_JOIN, [PURR_UNREAL_LEAVE] = PURR_REQUEST_LEAVE,
        [PURR_UNREAL_CONNECT] = PURR_REQUEST_CONNECT, [PURR_UNREAL_KICK] = PURR_REQUEST_KICK,
        [PURR_UNREAL_KICK_ALL] = PURR_REQUEST_KICK_ALL, [PURR_UNREAL_BAN] = PURR_REQUEST_BAN,
        [PURR_UNREAL_UNBAN] = PURR_REQUEST_UNBAN, [PURR_UNREAL_END] = PURR_REQUEST_END,
        [PURR_UNREAL_START] = PURR_REQUEST_START,
    };
    if ((size_t)ask >= sizeof kinds / sizeof kinds[0]) return 0;
    return process.api.request(m->embed, kinds[ask], text && text[0] ? text : NULL, number);
}

static const char *last_error(const purr_unreal_match *m)
{
    return m->error;
}

static void status(const purr_unreal_match *m, purr_unreal_status *out)
{
    purr_embed_status s;
    process.api.status_of(m->embed, &s);
    *out = (purr_unreal_status){
        .state = s.state, .reason = s.reason, .player = s.player, .ping_ms = s.ping_ms, .verified_tick = s.verified_tick,
        .predicted_tick = s.predicted_tick, .again_ticks = s.again_ticks, .disconnects = s.disconnects, .resyncs = s.resyncs, .server = s.server,
        .open = s.open, .quit = s.quit, .in_match = m->shown && m->packet.in_match, .consensus = s.consensus, .start_held = s.start_held,
        .match = s.match, .delay_ticks = s.delay_ticks, .sent_rate = s.sent_rate, .received_rate = s.received_rate,
        .again_rate = s.again_rate, .ahead_ticks = s.ahead_ticks, .join_progress = s.join_progress,
    };
    memcpy(out->room, s.room, sizeof s.room);
    memcpy(out->region, s.region, sizeof s.region);
    memcpy(out->message, s.message, sizeof s.message);
}

static void said(purr_unreal_match *m, const purr_unreal_said tell, void *user)
{
    static const purr_unreal_weight weights[] = {
        [PURR_EMBED_LINE] = PURR_UNREAL_LINE, [PURR_EMBED_WARNING] = PURR_UNREAL_WARNING, [PURR_EMBED_ERROR] = PURR_UNREAL_ERROR,
        [PURR_EMBED_QUIET] = PURR_UNREAL_QUIET,
    };
    for (purr_embed_said s; process.api.log_next(m->embed, &s);) {
        const bool placed = s.kind == PURR_EMBED_LOG_GAME_ERROR && s.line; // A Print String's own place is no news to anyone
        tell(user, weights[s.weight], s.text, s.size, placed ? s.file : "", placed ? s.line : 0);
    }
}

static const char *refused(const purr_unreal_match *m)
{
    return process.api.refused(m->embed);
}

_Static_assert((int)PURR_UNREAL_CONNECTED == (int)PURR_EMBED_SESSION_CONNECTED && (int)PURR_UNREAL_ASKED == (int)PURR_EMBED_SESSION_ASKED, "the kinds are purr/embed.h's");

static bool session_next(purr_unreal_match *m, purr_unreal_session *out)
{
    purr_embed_session_event e;
    if (!process.api.session_next(m->embed, &e)) return false;
    *out = (purr_unreal_session){ .kind = e.kind, .number = e.number, .request = e.request, .ok = e.ok };
    _Static_assert(sizeof out->room == sizeof e.room && sizeof out->text == sizeof e.text, "as long as purr/embed.h's");
    memcpy(out->room, e.room, sizeof e.room);
    memcpy(out->text, e.text, sizeof e.text);
    return true;
}

static const char *words_of(purr_unreal_match *m, const purr_unreal_words kind)
{
    static const purr_embed_words_kind kinds[] = {
        [PURR_UNREAL_WORDS_SESSION] = PURR_WORDS_SESSION, [PURR_UNREAL_WORDS_TRAVEL] = PURR_WORDS_TRAVEL,
        [PURR_UNREAL_WORDS_TRAVEL_NOTE] = PURR_WORDS_TRAVEL_NOTE,
    };
    return process.api.words(m->embed, kinds[kind]);
}

static uint32_t entity_count(const purr_unreal_match *m)
{
    return m->shown ? m->packet.entity_count : 0;
}

static bool entity(const purr_unreal_match *m, const uint32_t row, purr_unreal_entity *out)
{
    purr_view_entity e;
    if (!m->shown || !purr_view_packet_entity(&m->packet, row, &e)) return false;
    *out = (purr_unreal_entity){
        .birth = e.birth, .lineage = e.lineage, .parent = e.parent, .mine = (e.flags & PURR_VIEW_ENTITY_OWNED_BY_ME) != 0,
        .owned = (e.flags & PURR_VIEW_ENTITY_OWNED) != 0, .local = (e.flags & PURR_VIEW_ENTITY_LOCAL) != 0,
    };
    return true;
}

static bool has_bit(const uint64_t *bits, const uint32_t type)
{
    return (bits[type / 64] >> type % 64 & 1) != 0;
}

static void reads_first(purr_unreal_match *m, uint32_t type)
{
    const purr_view_type *t = m->shown ? purr_view_schema_type(m->schema, type) : NULL;
    if (t && t->kind == PURR_VIEW_TYPE_LOCAL && t->owner_type >= 0) t = purr_view_schema_type(m->schema, type = (uint32_t)t->owner_type);
    if (!t || (t->kind != PURR_VIEW_TYPE_COMPONENT && t->kind != PURR_VIEW_TYPE_SINGLETON && t->kind != PURR_VIEW_TYPE_EVENT)) return;
    const uint64_t bit = UINT64_C(1) << type % 64;
    m->unsaid = m->unsaid || !has_bit(m->read, type);
    m->read[type / 64] |= bit;
    if (m->whole || has_bit(m->carried, type) || t->kind == PURR_VIEW_TYPE_EVENT) return; // An event not listened for is gone
    if (m->running) return; // The embed's worlds are a later frame's than the packet: the one begun next has it
    m->carried[type / 64] |= bit;
    if (m->late_count == m->late_room) {
        const uint32_t room = m->late_room ? m->late_room * 2 : 4;
        late *grown = realloc(m->late, room * sizeof *grown);
        if (!grown) return;
        m->late = grown;
        m->late_room = room;
    }
    uint64_t *alone = calloc(m->words, sizeof *alone);
    if (!alone) return;
    alone[type / 64] = bit;
    uint32_t size = 0;
    const uint8_t *bytes = process.api.view_more(m->embed, alone, m->schema->type_count, &size);
    free(alone);
    uint8_t *kept = bytes ? malloc(size) : NULL;
    if (!kept) return; // The frame's worlds are gone: the next has it
    memcpy(kept, bytes, size);
    late *of = &m->late[m->late_count];
    char why[256];
    if (!purr_view_packet_open(&of->packet, kept, size, why, sizeof why) || of->packet.game_hash != m->schema->hash) {
        free(kept);
        return;
    }
    of->bytes = kept;
    m->late_count++;
    purr_view_index_add(&m->columns, &of->packet);
}

// A type is read from now on: each frame's packet has it, and the last one's rows of it are found where that hadn't. What
// a component has local comes with it
static void reads(purr_unreal_match *m, const uint32_t type)
{
    if (!m->shown || type / 64 >= m->words || (has_bit(m->read, type) && (m->whole || has_bit(m->carried, type)))) return;
    reads_first(m, type);
}

static const char *prefab(const purr_unreal_match *m, const uint32_t index)
{
    return m->shown && index < m->schema->prefab_count ? m->schema->prefabs[index] : NULL;
}

static bool has(purr_unreal_match *m, const uint32_t row, const char *component)
{
    const purr_view_type *type =
        m->shown ? purr_view_schema_find_type_kind(m->schema, component, PURR_VIEW_TYPE_COMPONENT) : NULL;
    if (type) reads(m, type->id);
    return type && purr_view_index_place(&m->columns, type->id, row) != PURR_PACKET_NONE;
}

static bool read_field(purr_unreal_match *m, const uint32_t row, const char *component, const char *field, void *out,
                       const uint32_t size)
{
    if (!m->shown) return false;
    const purr_view_type *type = purr_view_schema_find_type_kind(m->schema, component, PURR_VIEW_TYPE_COMPONENT);
    const purr_view_field *f = type ? purr_view_type_find_field(type, field, NULL) : NULL;
    if (!f || f->size != size) return false;
    reads(m, type->id);
    const uint32_t at = purr_view_index_place(&m->columns, type->id, row);
    if (at == PURR_PACKET_NONE) return false;
    const purr_view_section *section = purr_view_index_section(&m->columns, type->id);
    if (f->offset > section->stride || size > section->stride - f->offset) return false;
    memcpy(out, section->values + (size_t)at * section->stride + f->offset, size);
    return true;
}

static uint32_t find(purr_unreal_match *m, const uint64_t birth, const uint64_t lineage)
{
    return m->shown ? purr_view_index_entity(&m->columns, birth, lineage) : PURR_UNREAL_NONE;
}

// Every frame has the places, whatever is followed: they are read 10,000 times in one, with nothing asked of what is carried
static bool place_of(const purr_unreal_match *m, const uint32_t row, purr_unreal_place *out)
{
    const uint32_t at = m->shown ? purr_view_index_place(&m->columns, m->place, row) : PURR_PACKET_NONE;
    const purr_view_section *section = purr_view_index_section(&m->columns, m->place);
    purr_view_entity e;
    if (at == PURR_PACKET_NONE || !purr_view_packet_entity(&m->packet, row, &e)) return false;
    const uint8_t *value = section->values + (size_t)at * section->stride;
    memcpy(out->position, value + m->place_at[0], sizeof out->position);
    memcpy(out->rotation, value + m->place_at[1], sizeof out->rotation);
    memcpy(out->scale, value + m->place_at[2], sizeof out->scale);
    out->parent = e.parent;
    return true;
}

// Which of a level's own Actors an entity is, by its key and the streamed level it's in: the same entity is another one where
// a save has the level as it was before an update. An Actor of a simulated class has one of the first two beside its class
static const char *const of_level[] = {"PurrLevelActor", "PurrStreamActor", "PurrPlainActor"};

static void says_which(const purr_view_schema *schema, purr_shown_class *is)
{
    const purr_view_type *type = purr_view_schema_type(schema, is->type);
    for (size_t i = 0; type && i < sizeof of_level / sizeof *of_level; i++) {
        if (strcmp(type->name, of_level[i]) != 0) continue;
        const purr_view_field *which = purr_view_type_find_field(type, "Which", NULL), *stream = purr_view_type_find_field(type, "stream", NULL);
        const purr_view_field *last = stream && which && stream->offset > which->offset ? stream : which;
        if (last) is->as_size = (uint8_t)(last->offset + last->size);
    }
}

static void follow(purr_unreal_match *m, const purr_unreal_class *classes, const uint32_t count, const bool anew)
{
    if (!m->showing) m->showing = purr_shown_new();
    purr_shown_class *of = calloc((size_t)count + 2u, sizeof *of);
    for (uint32_t i = 0; of && i < count; i++) of[i] = (purr_shown_class){.type = classes[i].type, .part = classes[i].part, .refers = classes[i].refers};
    uint32_t all = count;
    for (int i = 0; of && m->shown && i < 2; i++) { // Past the program's own, so none of its class_index is another
        const purr_view_type *type = purr_view_schema_find_type_kind(m->schema, of_level[i], PURR_VIEW_TYPE_COMPONENT);
        if (type) of[all++] = (purr_shown_class){.type = type->id, .part = true};
    }
    for (uint32_t i = 0; of && m->shown && i < all; i++) says_which(m->schema, &of[i]);
    const bool follows = of && m->showing && m->shown && purr_shown_follow(m->showing, m->schema, of, all, PURR_SHOWN_PLACES | (anew ? PURR_SHOWN_ANEW : PURR_SHOWN_WHOLE));
    for (uint32_t i = count; follows && i < all; i++) reads(m, of[i].type);
    free(of);
    if (!follows) return;
    const purr_view_type *owner = purr_view_schema_find_type_kind(m->schema, "Owner", PURR_VIEW_TYPE_COMPONENT);
    reads(m, m->place);
    if (owner) reads(m, owner->id);
    for (uint32_t i = 0; i < count; i++) reads(m, classes[i].type);
    m->said = m->unsaid = true;
}

static bool changes(purr_unreal_match *m, purr_unreal_changes *out)
{
    *out = (purr_unreal_changes){0};
    if (!m->shown || !m->showing) return false;
    purr_shown_changes now;
    for (uint32_t i = 0; i < m->late_count; i++) purr_shown_add(m->showing, &m->late[i].packet);
    if (!purr_shown_changes_of(m->showing, m->schema, &m->packet, &now)) return false;
    *out = (purr_unreal_changes){
        .shown = (const purr_unreal_shown *)(const void *)now.shown, .came = now.came, .gone = now.gone, .moved = now.moved, .owned = now.owned,
        .came_count = now.came_count, .gone_count = now.gone_count, .moved_count = now.moved_count, .owned_count = now.owned_count,
    };
    return true;
}

// purr_unreal.h has a copy of it, as MSVC can't read the engine's headers
_Static_assert(sizeof(purr_unreal_shown) == sizeof(purr_shown_entity) && offsetof(purr_unreal_shown, lineage) == offsetof(purr_shown_entity, lineage)
                   && offsetof(purr_unreal_shown, row) == offsetof(purr_shown_entity, row)
                   && offsetof(purr_unreal_shown, class_index) == offsetof(purr_shown_entity, class_index)
                   && offsetof(purr_unreal_shown, owner) == offsetof(purr_shown_entity, owner)
                   && offsetof(purr_unreal_shown, mine) == offsetof(purr_shown_entity, mine), "purr_unreal_shown is purr_shown_entity");

static void hold(purr_unreal_match *m, const uint32_t slot)
{
    purr_shown_hold(m->showing, slot);
    purr_shown_again(m->showing, slot); // What it's made with may change it as it begins
}

static void again(purr_unreal_match *m, const uint32_t slot)
{
    purr_shown_again(m->showing, slot);
}

static void let_go(purr_unreal_match *m, const uint32_t slot)
{
    purr_shown_let_go(m->showing, slot);
}

static void values_of(purr_unreal_match *m, const uint32_t type, purr_unreal_values *out)
{
    *out = (purr_unreal_values){0};
    if (!m->shown || !m->showing) return;
    purr_shown_values now;
    purr_shown_values_of(m->showing, type, &now);
    *out = (purr_unreal_values){.slots = now.slots, .values = now.values, .count = now.count, .stride = now.stride};
}

static uint32_t lost(purr_unreal_match *m, const uint32_t type, const uint32_t **slots)
{
    *slots = NULL;
    return m->shown && m->showing ? purr_shown_lost(m->showing, type, slots) : 0;
}

static uint64_t build_of(const purr_unreal_match *m)
{
    return m->shown ? m->schema->hash : 0;
}

static uint32_t type_of(purr_unreal_match *m, const char *name)
{
    if (!m->shown) return PURR_UNREAL_NONE;
    const purr_view_type *type = purr_view_schema_find_type_kind(m->schema, name, PURR_VIEW_TYPE_COMPONENT);
    if (!type) type = purr_view_schema_find_type_kind(m->schema, name, PURR_VIEW_TYPE_STRUCT);
    if (!type) type = purr_view_schema_find_type_kind(m->schema, name, PURR_VIEW_TYPE_SINGLETON);
    if (!type) type = purr_view_schema_find_event(m->schema, name);
    if (type && type->kind == PURR_VIEW_TYPE_EVENT) reads(m, type->id);
    if (type) return type->id;
    char whole[256]; // What's local of a component is a type beside it, of the same name
    const size_t length = strlen(name), local = sizeof ".local" - 1;
    if (length <= local || length - local >= sizeof whole || strcmp(name + length - local, ".local") != 0) return PURR_UNREAL_NONE;
    memcpy(whole, name, length - local);
    whole[length - local] = '\0';
    type = purr_view_schema_find_type_kind(m->schema, whole, PURR_VIEW_TYPE_COMPONENT);
    return type && type->local_type >= 0 ? (uint32_t)type->local_type : PURR_UNREAL_NONE;
}

static bool field_of(const purr_unreal_match *m, const uint32_t type, const char *name, purr_unreal_field *out)
{
    const purr_view_type *t = m->shown ? purr_view_schema_type(m->schema, type) : NULL;
    const purr_view_field *f = t ? purr_view_type_find_field(t, name, NULL) : NULL;
    if (!f || f->offset > t->size || f->size > t->size - f->offset) return false;
    *out = (purr_unreal_field){.offset = f->offset, .size = f->size};
    const purr_view_shape *const is = f->shape;
    if (is->kind == PURR_SHAPE_LIST) out->element_size = is->item->size;
    if (is->kind == PURR_SHAPE_MAP || is->kind == PURR_SHAPE_SET) out->key_size = is->item->size;
    if (is->kind == PURR_SHAPE_MAP) out->element_size = is->value->size;
    return true;
}

static bool rows_of(purr_unreal_match *m, const uint32_t component, purr_unreal_rows *out)
{
    reads(m, component);
    const purr_view_section *section = m->shown ? purr_view_index_section(&m->columns, component) : NULL;
    *out = (purr_unreal_rows){0};
    if (!section) return false;
    *out = (purr_unreal_rows){.rows = section->rows, .values = section->stride ? section->values : NULL, .count = section->count, .stride = section->stride};
    return true;
}

static bool bytes_of(const purr_unreal_match *m, const uint8_t *handle, const uint8_t **out, uint32_t *size)
{
    uint32_t which;
    purr_view_bytes entry = {0};
    memcpy(&which, handle, sizeof which);
    const purr_view_packet *of = &m->packet; // The packet the handle is in
    for (uint32_t i = 0; i < m->late_count; i++)
        if ((uintptr_t)handle - (uintptr_t)m->late[i].bytes < m->late[i].packet.size) of = &m->late[i].packet;
    const bool found = m->shown && purr_view_packet_string_entry(of, which, &entry);
    *out = entry.data;
    *size = entry.size;
    return found;
}

static int by_number(const void *left, const void *right)
{
    const uint32_t a = *(const uint32_t *)left, b = *(const uint32_t *)right;
    return (a > b) - (a < b);
}

// A singleton's value, NULL for none: in the frame's packet, or in one that came late for it
static const uint8_t *singleton(purr_unreal_match *m, const uint32_t type, uint32_t *size)
{
    reads(m, type);
    purr_view_section section;
    if (purr_view_packet_singleton(&m->packet, type, &section)) return purr_view_section_singleton_value(&section, size);
    for (uint32_t i = 0; i < m->late_count; i++)
        if (purr_view_packet_singleton(&m->late[i].packet, type, &section)) return purr_view_section_singleton_value(&section, size);
    return NULL;
}

static bool singleton_of(purr_unreal_match *m, const uint32_t type, const uint8_t **out, uint32_t *size)
{
    *size = 0;
    *out = m->shown && type != PURR_UNREAL_NONE ? singleton(m, type, size) : NULL;
    return *out != NULL;
}

// purr/embed.h: the match keeps who is in it, a set of PlayerID, in a singleton every game built for another program has
static uint32_t players(purr_unreal_match *m, uint32_t *numbers, const uint32_t room)
{
    const purr_view_type *type = m->shown ? purr_view_schema_find_type_kind(m->schema, "PurrEmbedPlayers", PURR_VIEW_TYPE_SINGLETON) : NULL;
    const purr_view_field *f = type ? purr_view_type_find_field(type, "present", NULL) : NULL;
    uint32_t size = 0, count = 0;
    const uint8_t *value = f ? singleton(m, type->id, &size) : NULL;
    if (!value || size < 4 || f->offset > size - 4 || !bytes_of(m, value + f->offset, &value, &size) || size < 8) return 0;
    memcpy(&count, value, sizeof count); // Then a zero, and the numbers side by side
    if (count > (size - 8) / 4) return 0;
    const uint32_t given = count < room ? count : room;
    uint32_t *all = count ? malloc((size_t)count * sizeof *all) : NULL;
    if (!all) return 0;
    memcpy(all, value + 8, (size_t)count * sizeof *all);
    qsort(all, count, sizeof *all, by_number);
    if (given) memcpy(numbers, all, (size_t)given * sizeof *all);
    free(all);
    return count;
}

static bool next_event(purr_unreal_match *m, purr_unreal_event *out)
{
    purr_view_event e;
    if (!m->shown || !purr_view_event_iter_next(&m->events, &e)) return false;
    *out = (purr_unreal_event){
        .type = e.type_id, .verified = (e.flags & PURR_VIEW_EVENT_VERIFIED) != 0, .again = (e.flags & PURR_VIEW_EVENT_AGAIN) != 0,
        .birth = e.target_birth, .lineage = e.target_lineage, .value = e.value, .size = e.value_size,
    };
    return true;
}

static bool later(purr_unreal_match *m, const uint64_t birth, const uint64_t lineage)
{
    if (!m->shown || !m->events.index || !purr_shown_waits(m->showing, birth, lineage)) return false;
    const uint32_t place = m->events.index - 1u;
    if (m->later_count && m->later[m->later_count - 1u] == place) return true;
    if (m->later_count == m->later_room) {
        const uint32_t grown = m->later_room ? m->later_room * 2u : 16u;
        uint32_t *places = realloc(m->later, grown * sizeof *places);
        if (!places) return false;
        m->later = places;
        m->later_room = grown;
    }
    m->later[m->later_count++] = place;
    return true;
}

// Says a value to the match's writer (purr/embed_view.h), which puts each part where the match has it
static bool give(purr_view_writer *w, const purr_unreal_value *v)
{
    const purr_view_shape *const wanted = purr_view_write_next(w);
    switch (v->kind) {
    case PURR_UNREAL_TEXT: return purr_view_write_text(w, v->data, v->size);
    case PURR_UNREAL_LIST:
        if (!v->parts) return purr_view_write_packed_bytes(w, v->data, v->size, v->count); // An empty TArray doesn't say its item's size
        if (!purr_view_write_items(w, v->count)) return false;
        break;
    case PURR_UNREAL_STRUCT:
        if (wanted && wanted->kind == PURR_SHAPE_STRUCT && purr_view_schema_type(w->b->schema, (uint32_t)wanted->ref)->field_count != v->count) {
            char given[48];
            snprintf(given, sizeof given, "a struct of %u fields", v->count);
            return purr_view_write_refuse(w, given);
        }
        if (!purr_view_write_struct(w)) return false;
        break;
    default: return purr_view_write_bytes(w, v->data, v->size);
    }
    for (uint32_t i = 0; i < v->count; i++)
        if (!give(w, &v->parts[i])) return false;
    return true;
}

static const char *console_line(purr_unreal_match *m, const char *line, uint32_t mode)
{
    return m && process.api.console ? process.api.console(m->embed, line, mode) : NULL;
}

// The bytes the match reads of a command, till the next. False, and `why` says what's wrong
static bool build_command(purr_unreal_match *m, const purr_view_type *type, const purr_unreal_value *values, const uint32_t count,
                          const uint8_t **bytes, uint32_t *size, char *why, const uint32_t capacity)
{
    if (!type) {
        snprintf(why, capacity, "the match has no such command. Is its method marked COMMAND, and was the match built since?");
        return false;
    }
    if (count != type->field_count || !purr_view_cmd_begin(&m->sending, m->schema, type->id)) {
        snprintf(why, capacity, "the match's takes %u values and %u are given. Build the match again.", type->field_count, count);
        return false;
    }
    purr_view_writer w;
    purr_view_write_begin(&w, &m->sending, "the match's", NULL, NULL);
    for (uint32_t i = 0; i < count; i++) {
        if (purr_view_write_field(&w, i) && give(&w, &values[i])) continue;
        snprintf(why, capacity, "%s%s", w.why, w.unlike ? ". Build the match again." : ".");
        return false;
    }
    if (purr_view_cmd_finish(&m->sending, bytes, size)) return true;
    snprintf(why, capacity, "it's too big to send. Send less text or a shorter list.");
    return false;
}

static bool command(purr_unreal_match *m, const char *name, const uint64_t birth, const uint64_t lineage, const purr_unreal_value *values,
                    const uint32_t count, char *why, const uint32_t capacity)
{
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    if (!m->shown) {
        snprintf(why, capacity, "the match hasn't started yet.");
        return false;
    }
    const purr_view_type *type = purr_view_schema_find_command(m->schema, name);
    if (!build_command(m, type, values, count, &bytes, &size, why, capacity)) return false;
    if (process.api.command(m->embed, type->id, birth, lineage, bytes, size)) return true;
    snprintf(why, capacity, "%s", process.api.refused(m->embed));
    return false;
}

static bool opening(purr_unreal_match *m, const char *name, const purr_unreal_value *values, const uint32_t count, char *why,
                    const uint32_t capacity)
{
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    if (!m->shown && !learn(m, 0)) { // The build isn't known, or was another
        snprintf(why, capacity, "the match can't be read. Build it again.");
        return false;
    }
    const purr_view_type *type = purr_view_schema_find_command(m->schema, name);
    if (!build_command(m, type, values, count, &bytes, &size, why, capacity)) return false;
    if (process.api.opening(m->embed, type->id, bytes, size)) return true;
    snprintf(why, capacity, "%s", process.api.refused(m->embed));
    return false;
}

// The field Unreal calls `name`. One whose name means something in the match's own text has a `_` after it there
static const purr_view_field *input_field(const purr_view_type *type, const char *name, uint32_t *index)
{
    char other[256];
    const purr_view_field *f = purr_view_type_find_field(type, name, index);
    const int n = f ? 0 : snprintf(other, sizeof other, "%s_", name);
    return n > 0 && (size_t)n < sizeof other ? purr_view_type_find_field(type, other, index) : f;
}

static purr_unreal_input_set set_input(purr_unreal_match *m, const char *name, const purr_unreal_named *fields, const uint32_t count,
                                       const bool waited, char *why, const uint32_t capacity)
{
    if (!m->schema && !learn(m, 0)) return PURR_UNREAL_INPUT_LATER;
    char has[512];
    const uint32_t inputs = purr_view_schema_input_names(m->schema, "UnrealInput", has, sizeof has); // Without Input Actions', which is no struct of the game's
    const purr_view_type *own = purr_view_schema_find_input(m->schema, name);
    if (!inputs) {
        snprintf(why, capacity, "%s isn't in the running match as its input, so setting it did nothing. Take it in a simulated method, "
                                "SIMULATE(WithOwner) void Move(const %s& In), and build the match again", name, name);
        return PURR_UNREAL_INPUT_REFUSED;
    }
    if (!own) {
        snprintf(why, capacity, inputs > 1 ? "%s isn't an input of this match's, so setting it did nothing. The match's inputs are %s: set one of those, or "
                                             "build the match again if you just renamed it"
                                           : "%s isn't this match's input, so setting it did nothing. The match's input is %s: set that, or build the "
                                             "match again if you just renamed it", name, has);
        return PURR_UNREAL_INPUT_REFUSED;
    }
    if (!purr_view_cmd_begin(&m->sending, m->schema, own->id)) {
        snprintf(why, capacity, "%s can't be set. Build the match again", name);
        return PURR_UNREAL_INPUT_REFUSED;
    }
    char subject[256];
    snprintf(subject, sizeof subject, "the running match's %s", name);
    purr_view_writer w;
    purr_view_write_begin(&w, &m->sending, subject, NULL, NULL);
    for (uint32_t k = 0; k < count; k++) {
        uint32_t i = 0;
        const purr_view_field *f = input_field(own, fields[k].name, &i);
        if (!f) {
            snprintf(why, capacity, "the running match's %s has no %s, so it was built before this one. Build the match again", name, fields[k].name);
            return PURR_UNREAL_INPUT_REFUSED;
        }
        if (waited && f->accumulate) continue;
        if (!purr_view_write_field(&w, i) || !give(&w, &fields[k].value)) {
            snprintf(why, capacity, "%s%s", w.why, w.unlike ? ", so it was built before this one. Build the match again" : "");
            return PURR_UNREAL_INPUT_REFUSED;
        }
    }
    const uint8_t *bytes = NULL;
    uint32_t size = 0;
    if (purr_view_cmd_finish(&m->sending, &bytes, &size) && process.api.local_value(m->embed, own->id, 0, 0, bytes, size)) return PURR_UNREAL_INPUT_SET;
    snprintf(why, capacity, "%s wasn't set: %s", name, process.api.refused(m->embed));
    return PURR_UNREAL_INPUT_REFUSED;
}

static bool local(purr_unreal_match *m, const uint32_t type, const uint32_t offset, const uint64_t birth, const uint64_t lineage, const void *value,
                  const uint32_t size)
{
    return process.api.local_field(m->embed, type, offset, birth, lineage, value, size);
}

static void travel(const purr_unreal_match *m, purr_unreal_travel *out)
{
    purr_embed_travel t;
    process.api.travel_of(m->embed, &t);
    *out = (purr_unreal_travel){
        .state = t.state, .first = t.first, .kept = t.kept, .last = t.last, .shown = t.shown, .tick_rate = t.tick_rate, .checked = t.checked,
        .differs = t.differs, .unreadable = t.unreadable, .playing = t.playing, .other_build = t.other_build, .background = t.background,
        .followed = t.followed, .hash = t.hash, .expected = t.expected, .got = t.got, .fields_reset = t.fields_reset,
        .entities_dropped = t.entities_dropped, .tasks_dropped = t.tasks_dropped, .can = t.can,
    };
    _Static_assert((int)PURR_UNREAL_CAN_PAUSE == PURR_TRAVEL_CAN_PAUSE && (int)PURR_UNREAL_CAN_BACK == PURR_TRAVEL_CAN_BACK
                       && (int)PURR_UNREAL_CAN_STEP == PURR_TRAVEL_CAN_STEP && (int)PURR_UNREAL_CAN_CONTINUE == PURR_TRAVEL_CAN_CONTINUE
                       && (int)PURR_UNREAL_CAN_SAVE == PURR_TRAVEL_CAN_SAVE && (int)PURR_UNREAL_CAN_OPEN == PURR_TRAVEL_CAN_OPEN,
                   "each bit is the embed's");
    _Static_assert(sizeof out->why == sizeof t.why && sizeof out->refused == sizeof t.refused, "the embed's words fit");
    memcpy(out->why, t.why, sizeof t.why);
    memcpy(out->refused, t.refused, sizeof t.refused);
}

// purr/embed.h's calls that take and give plain values, passed on as they are
// <embed_api calls>
static void call_player_camera(purr_unreal_match *m, const double x, const double y, const double z, const double pitch, const double yaw, const double roll, const float field_of_view, const float aspect, const float near_clip, const float far_clip, const float half_height, const bool orthographic)
{
    process.api.player_camera(m->embed, x, y, z, pitch, yaw, roll, field_of_view, aspect, near_clip, far_clip, half_height, orthographic);
}

static void call_hears_verified(purr_unreal_match *m, const bool hears)
{
    process.api.hears_verified(m->embed, hears);
}

static uint32_t call_player_at(purr_unreal_match *m, const uint32_t place)
{
    return process.api.player_at(m->embed, place);
}

static void call_travel_keep(purr_unreal_match *m, const float seconds)
{
    process.api.travel_keep(m->embed, seconds);
}

static bool call_pause(purr_unreal_match *m, const bool paused)
{
    return process.api.pause(m->embed, paused);
}

static bool call_step(purr_unreal_match *m)
{
    return process.api.step(m->embed);
}

static bool call_show(purr_unreal_match *m, const uint32_t tick)
{
    return process.api.show(m->embed, tick);
}

static bool call_continue(purr_unreal_match *m)
{
    return process.api.go_on(m->embed);
}

static void call_replay_end(purr_unreal_match *m)
{
    process.api.replay_end(m->embed);
}

static void call_profile(purr_unreal_match *m, const bool on)
{
    process.api.profile(m->embed, on);
}

static void call_profile_clear(purr_unreal_match *m)
{
    process.api.profile_clear(m->embed);
}

static void call_desync_check(purr_unreal_match *m, const bool on)
{
    process.api.desync_check(m->embed, on);
}

static void call_correction_smoothing(purr_unreal_match *m, const float scale)
{
    process.api.correction_smoothing(m->embed, scale);
}

static void call_timeout(purr_unreal_match *m, const uint32_t seconds)
{
    process.api.timeout(m->embed, seconds);
}

static void call_late_join(purr_unreal_match *m, const int32_t how)
{
    process.api.late_join(m->embed, how);
}

static void call_network_says_lost(purr_unreal_match *m, const bool says)
{
    process.api.network_says_lost(m->embed, says);
}

static void call_network_reliable(purr_unreal_match *m, const uint32_t serial, const bool reliable)
{
    process.api.network_reliable(m->embed, serial, reliable);
}

static void call_network_takes_codes(purr_unreal_match *m, const bool takes)
{
    process.api.network_takes_codes(m->embed, takes);
}

static void call_consensus_registers(purr_unreal_match *m, const bool registers)
{
    process.api.consensus_registers(m->embed, registers);
}

static bool call_proof_wanted(purr_unreal_match *m)
{
    return process.api.proof_wanted(m->embed);
}
// </embed_api>

static const uint8_t *recording(purr_unreal_match *m, uint32_t *size)
{
    return process.api.recording(m->embed, size);
}

static bool replay(purr_unreal_match *m, const uint8_t *data, const uint32_t size)
{
    return process.api.replay(m->embed, data, size);
}

_Static_assert(sizeof(purr_unreal_checkpoint) == sizeof(purr_embed_checkpoint)
                   && offsetof(purr_unreal_checkpoint, converted) == offsetof(purr_embed_checkpoint, converted)
                   && offsetof(purr_unreal_checkpoint, lost) == offsetof(purr_embed_checkpoint, lost)
                   && offsetof(purr_unreal_checkpoint, said) == offsetof(purr_embed_checkpoint, said),
               "what comes of a checkpoint is laid out as the embed has it");

static const uint8_t *checkpoint_save(purr_unreal_match *m, uint32_t *size, purr_unreal_checkpoint *out)
{
    purr_embed_checkpoint its;
    const uint8_t *bytes = process.api.checkpoint_save_bytes(m->embed, size, &its);
    memcpy(out, &its, sizeof *out);
    return bytes;
}

static bool checkpoint_load(purr_unreal_match *m, const uint8_t *data, const uint32_t size, purr_unreal_checkpoint *out)
{
    purr_embed_checkpoint its;
    const bool loaded = process.api.checkpoint_load_bytes(m->embed, data, size, &its);
    memcpy(out, &its, sizeof *out);
    return loaded;
}

static bool change(purr_unreal_match *m, const uint32_t type, const uint32_t offset, const uint64_t birth, const uint64_t lineage, const void *value,
                   const uint32_t size)
{
    return process.api.match_field(m->embed, type, offset, birth, lineage, value, size);
}

static const char *fixed(const purr_unreal_match *m)
{
    return process.api.match_fixed(m->embed);
}

static const uint8_t *profile_window(purr_unreal_match *m, const float seconds, uint32_t *size)
{
    return process.api.profile_window(m->embed, seconds, size);
}

static void authenticates(purr_unreal_match *m, const bool on)
{
    process.api.authenticates(m->embed, on ? PURR_EMBED_WHO_CHECKED : PURR_EMBED_WHO_ANYONE);
}

static void prove(purr_unreal_match *m, const void *proof, const uint32_t size)
{
    process.api.prove(m->embed, proof, size);
}

static void prove_failed(purr_unreal_match *m, const char *message)
{
    process.api.prove_failed(m->embed, message);
}

static bool check_next(purr_unreal_match *m, uint64_t *id, const uint8_t **proof, uint32_t *size)
{
    purr_embed_check next;
    if (!process.api.check_next(m->embed, &next)) return false;
    *id = next.id;
    *proof = next.proof;
    *size = next.size;
    return true;
}

static bool check_answer(purr_unreal_match *m, const uint64_t id, const void *account, const uint32_t size, const char *message)
{
    return process.api.check_answer(m->embed, id, account, size, message);
}

static bool consensus_unregistered(purr_unreal_match *m, uint8_t simulation[32], uint32_t *players)
{
    return process.api.consensus_unregistered(m->embed, simulation, players);
}

static void consensus_registered(purr_unreal_match *m, const char *why)
{
    process.api.consensus_registered(m->embed, why);
}

static const char *edits_next(purr_unreal_match *m)
{
    return process.api.edits_next(m->embed);
}

_Static_assert(PURR_UNREAL_PACKET_TYPES == PURR_PACKET_TYPES && PURR_UNREAL_PACKET_BYTES == PURR_PACKET_BYTES, "purr/session.h's");

static uint32_t packet_type(purr_unreal_match *m, const char *name, const char *shape)
{
    return process.api.packet_type(m->embed, name, shape);
}

static bool hear_packets(purr_unreal_match *m, const uint32_t *types, const uint32_t count)
{
    return process.api.hear_packets(m->embed, types, count);
}

static bool send_packet(purr_unreal_match *m, const uint32_t type, const uint32_t *players, const uint32_t count, const void *data,
                        const uint32_t size)
{
    return process.api.send_packet(m->embed, type, players, count, data, size);
}

static const uint8_t *packet_next(purr_unreal_match *m, uint32_t *sender, uint32_t *type, uint32_t *size)
{
    return process.api.packet_next(m->embed, sender, type, size);
}

static bool edits_take(purr_unreal_match *m, const char *line)
{
    return process.api.edits_take(m->embed, line);
}

static void purr_sha256_bytes(const void *data, const uint64_t size, uint8_t out[32])
{
    purr_sha256_of(data, (size_t)size, out);
}

_Static_assert((int)PURR_UNREAL_GET_NONE == PURR_GET_NONE && (int)PURR_UNREAL_GET_MISSING == PURR_GET_MISSING && (int)PURR_UNREAL_GET_IDLE == PURR_GET_IDLE
                   && (int)PURR_UNREAL_GET_FETCHING == PURR_GET_FETCHING && (int)PURR_UNREAL_GET_READY == PURR_GET_READY
                   && (int)PURR_UNREAL_GET_FAILED == PURR_GET_FAILED, "the phases are get_purr.h's");

static purr_get *get_open(const char *release, const char *version, const uint32_t wait_ms)
{
    return purr_get_new(&(purr_get_release){.engine = "unreal", .text = release, .version = version, .wait_ms = wait_ms});
}

static uint32_t get_read(purr_get *g, uint64_t *got, uint64_t *bytes, char *words, const uint32_t capacity)
{
    purr_get_state is;
    purr_get_read(g, &is);
    *got = is.got;
    *bytes = is.bytes;
    if (capacity) snprintf(words, capacity, "%s", is.words);
    return is.phase;
}

static void get_other(const purr_get *g, const char *variable, const char *purr, const char *answer, char *out, const uint32_t capacity)
{
    purr_get_other(g, variable, purr, answer, out, capacity);
}

const purr_unreal_api *purr_unreal(void)
{
    static const purr_unreal_api api = {
        // <embed_api table>
        .player_camera = call_player_camera, .hears_verified = call_hears_verified, .player_at = call_player_at,
        .keep = call_travel_keep, .pause = call_pause, .step = call_step, .show = call_show, .go_on = call_continue,
        .replay_end = call_replay_end, .profile = call_profile, .profile_clear = call_profile_clear,
        .desync_check = call_desync_check, .correction_smoothing = call_correction_smoothing, .timeout = call_timeout,
        .late_join = call_late_join, .network_says_lost = call_network_says_lost,
        .network_reliable = call_network_reliable, .network_takes_codes = call_network_takes_codes,
        .consensus_registers = call_consensus_registers, .proof_wanted = call_proof_wanted,
        // </embed_api>
        .version = PURR_UNREAL_VERSION, .open = open_match, .close = close_match, .key = key, .frame = frame, .frame_begin = frame_begin, .frame_ready = frame_ready, .request = request, .last_error = last_error,
        .status = status, .log = said, .refused = refused, .session_next = session_next, .words = words_of, .players = players, .entity_count = entity_count, .entity = entity, .has = has, .read = read_field,
        .build = build_of, .type = type_of, .field = field_of, .rows = rows_of, .singleton = singleton_of, .bytes = bytes_of,
        .find = find, .place = place_of, .follow = follow, .changes = changes, .hold = hold, .again = again, .let_go = let_go, .values = values_of, .lost = lost,
        .prefab = prefab, .event = next_event, .later = later, .command = command, .opening = opening, .set_input = set_input, .console = console_line, .local = local,
        .travel = travel, .recording = recording,
        .replay = replay, .checkpoint_save = checkpoint_save, .checkpoint_load = checkpoint_load, .change = change, .fixed = fixed,
        .profile_window = profile_window,
        .authenticates = authenticates, .prove = prove, .prove_failed = prove_failed,
        .check_next = check_next, .check_answer = check_answer,
        .consensus_unregistered = consensus_unregistered,
        .consensus_registered = consensus_registered,
        .packet_type = packet_type, .hear_packets = hear_packets, .send_packet = send_packet, .packet_next = packet_next,
        .edits_next = edits_next, .edits_take = edits_take,
        .get_open = get_open, .get_close = purr_get_free, .get_begin = purr_get_begin, .get_stop = purr_get_stop, .get_read = get_read,
        .get_folder = purr_get_folder, .get_command = purr_get_command, .get_other = get_other,
        .sha256 = purr_sha256_bytes,
    };
    return &api;
}
