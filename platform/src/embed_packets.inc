// Packets between players' machines, for code of the other program's that no match reaches (purr/embed.h,
// purr_embed_send_packet): what each type is called, what this machine hears and what came for it. The session's own half
// is purr_session_send_packet, and what a type's bytes say is the other program's.

#define PACKET_TYPES_MOST 256u         // Of one game: past the most a machine hears, as most of them it may only send
#define PACKETS_WAIT_BYTES (1u << 20u) // What waits for a program that doesn't ask: past that the oldest go
#define PACKET_WAITS_SECONDS 2.0       // A program that doesn't ask, as a hidden page's: what was said then is over
#define PACKET_SAID_SECONDS 5.0        // A game that sends each frame hears once in so long why it can't

typedef struct packet_type {
    uint32_t type;
    char *name, *shape;
    double said_at[PURR_PACKET_NO_RELAY + 1u]; // When it was last said why one wasn't sent, by purr_packet_result
} packet_type;

typedef struct packet_head {
    double at; // When it came
    uint32_t sender, type, size, zero;
} packet_head;

typedef struct packet_kept {
    uint32_t type, named, players, size; // `players` numbers and `size` bytes come after it. Not `named`: for everyone
} packet_kept;

static struct {
    packet_type *types;
    uint32_t type_count;
    uint32_t hears[PURR_PACKET_TYPES];
    uint32_t hear_count;
    uint8_t *bytes; // What came, each behind its packet_head: from `next` on
    uint32_t next, size, room;
    uint8_t given[PURR_PACKET_BYTES + 1u]; // The last one asked for
    uint8_t *kept; // Those sent while a frame ran beside the program, each behind its packet_kept...
    uint32_t kept_size, kept_room;
    purr_packet_counts counts; // ...by what the session had counted as the frame began
    double counts_at;
} packets;

static void packets_end(void)
{
    for (uint32_t i = 0; i < packets.type_count; i++) {
        free(packets.types[i].name);
        free(packets.types[i].shape);
    }
    free(packets.types);
    free(packets.bytes);
    free(packets.kept);
    memset(&packets, 0, sizeof packets);
    if (purr_run_session) (void)purr_session_hear_packets(purr_run_session, NULL, 0, NULL, NULL);
}

static void packet_came(void *user, const purr_player_id sender, const uint32_t type, const uint8_t *data, const uint32_t size)
{
    (void)user;
    const packet_head head = {.at = purr_run_now, .sender = sender.id, .type = type, .size = size};
    const uint32_t needs = (uint32_t)sizeof head + size;
    packet_head old;
    while (packets.next < packets.size && packets.size - packets.next + needs > PACKETS_WAIT_BYTES) {
        memcpy(&old, packets.bytes + packets.next, sizeof old);
        packets.next += (uint32_t)sizeof old + old.size;
    }
    if (packets.next && (packets.next == packets.size || packets.size + needs > packets.room)) {
        memmove(packets.bytes, packets.bytes + packets.next, packets.size - packets.next);
        packets.size -= packets.next;
        packets.next = 0u;
    }
    if (packets.size + needs > packets.room) {
        const uint32_t room = packets.room * 2u > packets.size + needs ? packets.room * 2u : packets.size + needs + 4096u;
        uint8_t *bytes = realloc(packets.bytes, room);
        if (!bytes) return; // As one lost on its way
        packets.bytes = bytes;
        packets.room = room;
    }
    memcpy(packets.bytes + packets.size, &head, sizeof head);
    if (size) memcpy(packets.bytes + packets.size + sizeof head, data, size);
    packets.size += needs;
}

// The session a frame is about to run may be another than the last's: a build that came in made it
static void packets_heard(void)
{
    if (purr_run_session) (void)purr_session_hear_packets(purr_run_session, packets.hears, packets.hear_count, packet_came, NULL);
}

static packet_type *packet_named(const uint32_t type)
{
    for (uint32_t i = 0; i < packets.type_count; i++) if (packets.types[i].type == type) return &packets.types[i];
    return NULL;
}

uint32_t purr_embed_packet_type(purr_embed *e, const char *name, const char *shape)
{
    if (!here(e) || !name || !name[0] || !shape) return (void)refuse("a packet type needs a name and its fields."), 0u;
    // Both, a zero byte between them: a type whose fields change is another, so no machine reads one of the other's
    const size_t names = strlen(name) + 1u, shapes = strlen(shape);
    char *both = malloc(names + shapes);
    if (!both) return (void)refuse("out of memory."), 0u;
    memcpy(both, name, names);
    memcpy(both + names, shape, shapes);
    const uint64_t hash = purr_hash(both, (uint32_t)(names + shapes));
    free(both);
    uint32_t type = (uint32_t)(hash ^ hash >> 32u);
    if (!type) type = 1u;
    const packet_type *had = packet_named(type);
    if (had) {
        if (!strcmp(had->name, name) && !strcmp(had->shape, shape)) return took(), type;
        char why[PURR_REFUSAL_BYTES];
        snprintf(why, sizeof why, "the packets %s and %s have the same number (%08x) by chance, so a machine couldn't tell them "
                 "apart. Rename one of them, or one of its fields.", had->name, name, (unsigned)type);
        return (void)refuse(why), 0u;
    }
    if (packets.type_count == PACKET_TYPES_MOST) return (void)refuse("a game has 256 types of packets at most."), 0u;
    packet_type *types = realloc(packets.types, (packets.type_count + 1u) * sizeof *types);
    if (!types) return (void)refuse("out of memory."), 0u;
    packets.types = types;
    packet_type made = {.type = type, .name = malloc(names), .shape = malloc(shapes + 1u)};
    if (!made.name || !made.shape) {
        free(made.name);
        free(made.shape);
        return (void)refuse("out of memory."), 0u;
    }
    memcpy(made.name, name, names);
    memcpy(made.shape, shape, shapes + 1u);
    for (uint32_t i = 0; i <= PURR_PACKET_NO_RELAY; i++) made.said_at[i] = -PACKET_SAID_SECONDS;
    types[packets.type_count++] = made;
    return took(), type;
}

bool purr_embed_hear_packets(purr_embed *e, const uint32_t *types, const uint32_t count)
{
    if (!here(e)) return refuse(not_running);
    if (count > PURR_PACKET_TYPES) return refuse("a machine hears 32 types of packets at most. Unsubscribe from one first, or give "
                                                 "several kinds of one add-on's one type with a field that says which it is.");
    for (uint32_t i = 0; i < count; i++) if (!types || !packet_named(types[i])) return refuse("that is no type of packet of this game's.");
    if (count) memcpy(packets.hears, types, count * sizeof *types);
    packets.hear_count = count;
    packets_heard();
    return took();
}

// One that wasn't sent, in the log once in a while, as code that sends each frame would fill it: the call says it each time
static void packet_refused(char why[PURR_REFUSAL_BYTES], packet_type *of, const purr_packet_result result, const uint32_t size,
                           const purr_session_state state, const bool watches, const double now)
{
    purr_packet_refusal(why, purr_run_front(), result, of->name, size, state, watches);
    if (now >= of->said_at[result] && now - of->said_at[result] < PACKET_SAID_SECONDS) return;
    of->said_at[result] = now;
    said_refused(why);
}

// Sent while a frame runs beside the program: whether each may go is told at once, from the counts as that frame began,
// and the session has them once the frame is over (packets_kept_send)
static bool packet_keep(packet_type *of, const uint32_t *players, const uint32_t count, const void *data, const uint32_t size)
{
    const purr_packet_result result = purr_packet_count(&packets.counts, of->type, size, packets.counts_at);
    if (result != PURR_PACKET_SENT) {
        char why[PURR_REFUSAL_BYTES]; // (`refused` is the frame's thread's meanwhile)
        packet_refused(why, of, result, size, PURR_SESSION_CONNECTED, false, packets.counts_at);
        return false;
    }
    const uint32_t named = players ? count * (uint32_t)sizeof *players : 0u;
    const packet_kept head = {of->type, players != NULL, players ? count : 0u, size};
    const uint32_t needs = (uint32_t)sizeof head + named + ((size + 3u) & ~3u);
    if (packets.kept_size + needs > packets.kept_room) {
        const uint32_t room = packets.kept_room * 2u > packets.kept_size + needs ? packets.kept_room * 2u : packets.kept_size + needs + 4096u;
        packets.kept = purr_realloc(packets.kept, packets.kept_room, room);
        packets.kept_room = room;
    }
    uint8_t *at = packets.kept + packets.kept_size;
    memcpy(at, &head, sizeof head);
    if (named) memcpy(at + sizeof head, players, named);
    if (size) memcpy(at + sizeof head + named, data, size);
    packets.kept_size += needs;
    return true;
}

#if !defined(__wasm__)
static void packets_begin_beside(void)
{
    if (packets.type_count) purr_session_packet_counts(purr_run_session, &packets.counts);
    packets.counts_at = purr_run_now;
}
#endif

static void packets_kept_send(void)
{
    const uint32_t size = packets.kept_size;
    packets.kept_size = 0;
    for (uint32_t at = 0; at < size;) {
        packet_kept head;
        memcpy(&head, packets.kept + at, sizeof head);
        at += (uint32_t)sizeof head;
        const uint32_t *to = (const uint32_t *)(const void *)(packets.kept + at);
        at += head.players * (uint32_t)sizeof *to;
        // (One that left the match meanwhile: the packet is as one lost on its way)
        (void)purr_embed_send_packet(&the_embed, head.type, head.named ? to : NULL, head.players, packets.kept + at, head.size);
        at += (head.size + 3u) & ~3u; // Each at a uint32_t's place
    }
}

bool purr_embed_send_packet(purr_embed *e, const uint32_t type, const uint32_t *players, const uint32_t count, const void *data,
                            const uint32_t size)
{
    if (e == &the_embed && beside.going && !on_beside && beside.status.state == PURR_SESSION_CONNECTED && beside.status.player) {
        packet_type *kept = packet_named(type);
        if (kept) return packet_keep(kept, players, count, data, size);
    }
    if (!here(e) || !purr_run_game || !purr_run_session) return refuse(not_running);
    packet_type *of = packet_named(type);
    if (!of) return refuse("that is no type of packet of this game's.");
    _Static_assert(sizeof(purr_player_id) == sizeof(uint32_t), "a player is its number");
    const purr_packet_result result = purr_session_send_packet(purr_run_session, type, (const purr_player_id *)players, count, data, size);
    if (result == PURR_PACKET_SENT) return took();
    char why[PURR_REFUSAL_BYTES];
    packet_refused(why, of, result, size, purr_session_status_of(purr_run_session).client.state, purr_session_watches(purr_run_session),
                   purr_run_now);
    return refuse(why);
}

const uint8_t *purr_embed_packet_next(purr_embed *e, uint32_t *sender, uint32_t *type, uint32_t *size)
{
    if (e == &the_embed && !packets.hear_count) return NULL; // With no wait for a frame beside the program
    if (!here(e)) return NULL;
    while (packets.next < packets.size) {
        packet_head head;
        memcpy(&head, packets.bytes + packets.next, sizeof head);
        const uint8_t *bytes = packets.bytes + packets.next + sizeof head;
        packets.next += (uint32_t)sizeof head + head.size;
        bool hears = false; // One no longer heard may still have waited
        for (uint32_t i = 0; i < packets.hear_count; i++) hears = hears || packets.hears[i] == head.type;
        const double waited = purr_run_now - head.at;
        if (!hears || waited < 0.0 || waited > PACKET_WAITS_SECONDS) continue;
        if (head.size) memcpy(packets.given, bytes, head.size);
        *sender = head.sender;
        *type = head.type;
        *size = head.size;
        return packets.given;
    }
    return NULL;
}
