// Private to session_consensus.h: a match closed by hand (purr_consensus_hand). Each tick is written as the relay writes a
// decision, out of what the recording has for those who follow it and what the caller says for those it took, and only
// then run, by the playback that runs a recording. So a hand can do nothing a room can't, and all it did can be kept.
#pragma once

typedef struct hand_command {
    uint8_t seat, size;
    uint8_t data[CONSENSUS_INLINE];
} hand_command;

struct purr_consensus_hand {
    purr_consensus_playback play;    // The match itself, whose rows are made here
    purr_consensus_playback follows; // The recording, only ever decoded. No client: there is none
    void (*let_go)(void *input, const void *held);
    uint64_t taken, gone;    // Who does as they're told, and who of them left
    uint64_t returned;       // Given back since the last tick: what the recording holds for them goes whole
    bool over, failed;
    uint8_t *inputs;         // A seat's input as the game has it, `input_size` bytes each
    uint8_t wire[CONSENSUS_PLAYERS][CONSENSUS_INLINE]; // ...and as the room carries it
    uint8_t sizes[CONSENSUS_PLAYERS];
    hand_command commands[PURR_COMMANDS_PER_TICK];
    uint32_t command_count;
    purr_sha256 rows;
    uint32_t row_limit, row_room, row_size; // The most a relay's row has, and what `row` has room for
    uint8_t *row;
    char error[PURR_MESSAGE_BYTES];
};

static bool hand_says(purr_consensus_hand *hand, const char *error)
{
    copy_message(hand->error, error, sizeof hand->error - 1u);
    return false;
}

static consensus_client *hand_room(const purr_consensus_hand *hand)
{
    return hand->play.client->consensus;
}

static bool hand_seat(purr_consensus_hand *hand, uint32_t seat)
{
    if (hand->failed) return hand_says(hand, "This match failed and can't go on. Start again from an earlier tick.");
    if (seat < hand_room(hand)->players) return true;
    snprintf(hand->error, sizeof hand->error, "This match has players 1 to %u.", hand_room(hand)->players);
    return false;
}

static bool hand_taken(purr_consensus_hand *hand, uint32_t seat)
{
    if (!hand_seat(hand, seat)) return false;
    if (hand->taken & consensus_bit(seat)) return true;
    return hand_says(hand, "You don't control this player. Take control of them first.");
}

purr_consensus_hand *purr_consensus_hand_open(const purr_game *game, const purr_consensus_record *record, void *world,
                                              void (*let_go)(void *input, const void *held))
{
    if (!world || !consensus_plays(game, record)) return NULL;
    const uint32_t limit = record->ticks ? consensus_record_checked(record) : 0;
    if (record->ticks && !limit) return NULL;
    purr_consensus_hand *hand = calloc(1, sizeof *hand);
    if (!hand) return NULL;
    purr_consensus_record made = *record;
    made.ticks = CONSENSUS_MOST_TICKS;
    made.compact = true;
    made.legacy = false;
    hand->let_go = let_go;
    hand->over = !record->ticks;
    hand->row_limit = purr_consensus_record_limit(1, record->players, 2, false, true);
    // A tick of the recording is never cut short, even where it held commands in the room its inputs left
    hand->row_room = CONSENSUS_FRAME + PURR_COMMANDS_PER_TICK * (CONSENSUS_INLINE + 8u);
    hand->row = malloc(hand->row_room);
    hand->inputs = calloc(record->players, (size_t)game->input_size + 1u);
    hand->play = (purr_consensus_playback){.client = consensus_reader(game, &made, world), .limit = hand->row_room};
    if (record->ticks) {
        hand->follows = (purr_consensus_playback){.client = consensus_reader(game, record, NULL),
                                                  .rows = {record->data, record->size, 0, false}, .limit = limit};
    }
    purr_sha256_init(&hand->rows);
    if (hand->row && hand->inputs && hand->play.client && (!record->ticks || hand->follows.client)) return hand;
    purr_consensus_hand_close(hand);
    return NULL;
}

void purr_consensus_hand_close(purr_consensus_hand *hand)
{
    if (!hand) return;
    if (hand->play.client) purr_consensus_playback_close(&hand->play);
    if (hand->follows.client) purr_consensus_playback_close(&hand->follows);
    free(hand->inputs);
    free(hand->row);
    free(hand);
}

void *purr_consensus_hand_input(purr_consensus_hand *hand, uint32_t seat)
{
    if (!hand_taken(hand, seat)) return NULL;
    const purr_game *g = hand->play.client->game;
    if (g->set_input) return hand->inputs + (size_t)seat * g->input_size;
    hand_says(hand, "This game reads no input: its players act with commands.");
    return NULL;
}

// The input as the game's own players would send it, which rounds what they'd round
static bool hand_pack(purr_consensus_hand *hand, uint32_t seat)
{
    purr_client *c = hand->play.client;
    const purr_game *g = c->game;
    if (!g->set_input) return true;
    void *input = hand->inputs + (size_t)seat * g->input_size;
    uint8_t *wire = hand->wire[seat];
    uint32_t n = g->write_input(input, wire, g->max_input_bytes);
    if (n && g->read_input(wire, n, input)) n = g->write_input(input, wire, g->max_input_bytes);
    hand->sizes[seat] = (uint8_t)n;
    return (n && consensus_input(c, wire, n)) || hand_says(hand, "This input can't be sent: a player's machine couldn't make it.");
}

bool purr_consensus_hand_set(purr_consensus_hand *hand, uint32_t seat)
{
    return purr_consensus_hand_input(hand, seat) && hand_pack(hand, seat);
}

// The seat's input is its own from here: what it holds, let go of
static bool hand_loose(purr_consensus_hand *hand, uint32_t seat)
{
    purr_client *c = hand->play.client;
    const purr_game *g = c->game;
    const consensus_client *room = c->consensus;
    if (!g->set_input) return true;
    uint8_t *input = hand->inputs + (size_t)seat * g->input_size;
    memset(input, 0, g->input_size);
    const bool holds = (room->active & consensus_bit(seat)) && room->sizes[seat] && g->read_input(room->held[seat], room->sizes[seat], c->input);
    if (hand->let_go) hand->let_go(input, holds ? c->input : NULL);
    return hand_pack(hand, seat);
}

bool purr_consensus_hand_take(purr_consensus_hand *hand, uint32_t seat)
{
    if (!hand_seat(hand, seat)) return false;
    const uint64_t bit = consensus_bit(seat);
    const bool here = (hand->taken & bit) && !(hand->gone & bit);
    if (!here && !hand_loose(hand, seat)) return false;
    hand->taken |= bit;
    hand->gone &= ~bit;
    return true;
}

static void hand_forget_commands(purr_consensus_hand *hand, uint32_t seat)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < hand->command_count; i++) {
        if (hand->commands[i].seat != seat) hand->commands[kept++] = hand->commands[i];
    }
    hand->command_count = kept;
}

bool purr_consensus_hand_give(purr_consensus_hand *hand, uint32_t seat)
{
    if (!hand_taken(hand, seat)) return false;
    if (hand->over) return hand_says(hand, hand->follows.client ? "The recording has ended, so there is nothing to follow."
                                                                : "This match has no recording to follow.");
    const uint64_t bit = consensus_bit(seat);
    hand->taken &= ~bit;
    hand->gone &= ~bit;
    hand->returned |= bit;
    hand_forget_commands(hand, seat);
    return true;
}

bool purr_consensus_hand_leave(purr_consensus_hand *hand, uint32_t seat)
{
    if (!hand_taken(hand, seat)) return false;
    hand->gone |= consensus_bit(seat);
    hand_forget_commands(hand, seat);
    return true;
}

bool purr_consensus_hand_command(purr_consensus_hand *hand, uint32_t seat, const uint8_t *data, uint32_t size)
{
    if (!hand_taken(hand, seat)) return false;
    if (hand->gone & consensus_bit(seat)) return hand_says(hand, "This player left the match. Take control of them again first.");
    const purr_game *g = hand->play.client->game;
    uint32_t channel = 0;
    if (!g->command || !g->check_command) return hand_says(hand, "This game has no commands.");
    if (size > CONSENSUS_INLINE) {
        snprintf(hand->error, sizeof hand->error, "A command has %u bytes at most in a Consensus room, and this one has %u.",
                 (uint32_t)CONSENSUS_INLINE, size);
        return false;
    }
    if (!data || !size || !g->check_command(data, size, &channel)) return hand_says(hand, "This is no command of this game.");
    if (channel) return hand_says(hand, "Consensus runs the commands of the default channel alone, and this one is in another.");
    if (hand->command_count == PURR_COMMANDS_PER_TICK) {
        snprintf(hand->error, sizeof hand->error, "A tick takes %u commands at most. Run a tick before the next one.", PURR_COMMANDS_PER_TICK);
        return false;
    }
    hand_command *command = &hand->commands[hand->command_count++];
    command->seat = (uint8_t)seat;
    command->size = (uint8_t)size;
    memcpy(command->data, data, size);
    return true;
}

// Nothing more of the recording is followed: whoever wasn't taken lets go of everything and stays
static bool hand_follow_ends(purr_consensus_hand *hand)
{
    hand->over = true;
    for (uint32_t p = 0; p < hand->follows.client->consensus->players; p++) {
        if (!(hand->taken & consensus_bit(p)) && !hand_loose(hand, p)) return false;
    }
    return true;
}

// The recording's next tick into its reader: false for one that can't be read
static bool hand_follow(purr_consensus_hand *hand)
{
    if (hand->over) return true;
    purr_client *c = hand->follows.client;
    consensus_client *room = c->consensus;
    purr_reader *r = &hand->follows.rows;
    if (room->replayed == room->limit || (room->agreed && room->replayed == room->agreed_tick)) return hand_follow_ends(hand);
    pending_frame frame;
    const uint32_t start = r->at;
    if (!consensus_decode(c, r, true, 0, NULL, &frame) || r->at - start > hand->follows.limit) {
        return hand_says(hand, "The recording can't be read: it's no match of this build.");
    }
    if (frame.edits_size) return hand_follow_ends(hand); // As in purr_consensus_playback_next
    room->replayed++;
    return room->replayed != room->limit || r->at == r->size
        || hand_says(hand, "The recording goes on past its last tick, so it's no match of this build.");
}

static void hand_put_mask(const consensus_client *room, purr_writer *w, uint64_t set)
{
    for (uint32_t at = 0; at < room->players; at += 8u) purr_write_u8(w, (uint8_t)(set >> at));
}

static void hand_put_command(const consensus_client *room, purr_writer *w, uint32_t sent[CONSENSUS_PLAYERS], uint32_t seat,
                             const uint8_t *opening, uint32_t opening_size, const uint8_t *data, uint32_t size)
{
    purr_write_u8(w, (uint8_t)seat);
    purr_write_varint(w, room->received[seat] + ++sent[seat]);
    purr_write_u8(w, (uint8_t)(opening_size + size));
    if (opening_size) purr_write_bytes(w, opening, opening_size);
    purr_write_bytes(w, data, size);
}

// Joins and leaves, into `w`: how many. `*changed` gets who of them, and `*first` who joined first
static uint32_t hand_put_events(const purr_consensus_hand *hand, purr_writer *w, uint64_t *active, uint64_t *changed, uint32_t *first)
{
    const consensus_client *room = hand_room(hand);
    const bool follows = !hand->over;
    uint64_t joined = 0;
    uint32_t events = 0;
    // The recording's own, in its order: who comes first opens the match
    const consensus_client *from = follows ? hand->follows.client->consensus : NULL;
    for (uint32_t i = 0; follows && i < from->row.events; i++) {
        const uint8_t *event = hand->follows.rows.data + from->row.events_at + 2u * i;
        const uint64_t bit = consensus_bit(event[1]);
        // A taken one comes where the recording has them come, and only leaves when told
        const bool joins = event[0] != CONSENSUS_LEAVES;
        if ((hand->taken & bit) && (!joins || (hand->gone & bit))) continue;
        if ((joined & bit) || ((*active & bit) != 0) == joins) continue;
        if (joins && !joined) *first = event[1];
        if (joins) joined |= bit;
        *active ^= bit;
        *changed |= bit;
        purr_write_u8(w, event[0]);
        purr_write_u8(w, event[1]);
        events++;
    }
    // Then whoever isn't as they should be: a taken one is there until they leave, and one given back as the recording has them
    uint64_t wanted = hand->taken & ~hand->gone;
    wanted |= ~hand->taken & (follows ? from->active : *active);
    for (uint32_t p = 0; p < room->players; p++) {
        const uint64_t bit = consensus_bit(p);
        if (!((*active ^ wanted) & bit) || (joined & bit)) continue;
        const bool joins = (wanted & bit) != 0;
        if (joins && !joined) *first = p;
        if (joins) joined |= bit;
        *active ^= bit;
        *changed |= bit;
        purr_write_u8(w, joins ? CONSENSUS_JOINS : CONSENSUS_LEAVES);
        purr_write_u8(w, (uint8_t)p);
        events++;
    }
    return events;
}

static uint32_t hand_put_commands(purr_consensus_hand *hand, purr_writer *w, uint64_t active, uint32_t first)
{
    const consensus_client *room = hand_room(hand);
    const purr_game *g = hand->play.client->game;
    uint32_t sent[CONSENSUS_PLAYERS] = {0}, count = 0;
    if (!hand->over) {
        const purr_client *c = hand->follows.client;
        const consensus_client *from = c->consensus;
        // What the match opened with is its first commands, of whoever joined first
        if (!room->replayed && from->heard && first < room->players) {
            const uint8_t mark[2] = {CONSENSUS_OPENING, CONSENSUS_OPENING};
            const uint32_t size = consensus_opening_size(g, from->heard);
            const uint8_t *at = from->heard + g->start_opening + CONSENSUS_OPENING_HEAD, *end = at + size;
            while (at + 2 <= end && count < PURR_COMMANDS_PER_TICK) {
                const uint32_t n = (uint32_t)at[0] | (uint32_t)at[1] << 8u;
                hand_put_command(room, w, sent, first, mark, sizeof mark, at + 2, n);
                at += 2u + n;
                count++;
            }
        }
        if (from->row.commands_at) {
            purr_reader r = {c->packet, CONSENSUS_FRAME, from->row.commands_at, false};
            for (uint32_t left = purr_read_u8(&r); left && count < PURR_COMMANDS_PER_TICK; left--) {
                const uint32_t seat = purr_read_varint(&r);
                purr_read_varint(&r); // Its number there. Here it may have another
                const uint32_t n = purr_read_varint(&r);
                const uint8_t *data = purr_read_bytes(&r, n);
                if (!data || ((hand->taken | ~active) & consensus_bit(seat))) continue;
                hand_put_command(room, w, sent, seat, NULL, 0, data, n);
                count++;
            }
        }
    }
    uint32_t taken = 0;
    for (; taken < hand->command_count && count < PURR_COMMANDS_PER_TICK; taken++, count++) {
        const hand_command *command = &hand->commands[taken];
        if (w->size + command->size + 8u > hand->row_limit) break; // No relay's tick has room for it: the next one's
        hand_put_command(room, w, sent, command->seat, NULL, 0, command->data, command->size);
    }
    hand->command_count -= taken;
    memmove(hand->commands, hand->commands + taken, hand->command_count * sizeof *hand->commands);
    return count;
}

// The next tick's decision into `row`
static bool hand_write(purr_consensus_hand *hand)
{
    const consensus_client *room = hand_room(hand);
    const consensus_client *from = hand->over ? NULL : hand->follows.client->consensus;
    purr_writer w = {hand->row, hand->row_room, 0, false, false};
    purr_write_varint(&w, room->replayed);
    const uint32_t flags_at = w.size;
    purr_write_u8(&w, 0);
    uint8_t flags = 0;

    uint8_t pairs[4 * CONSENSUS_PLAYERS];
    purr_writer events = {pairs, sizeof pairs, 0, false, false};
    uint64_t active = room->active, changed = 0, late = 0, same = 0;
    uint32_t first = CONSENSUS_PLAYERS;
    const uint32_t count = hand_put_events(hand, &events, &active, &changed, &first);
    if (count) {
        flags |= 1u;
        purr_write_varint(&w, count);
        purr_write_bytes(&w, pairs, events.size);
    }

    // Each input whole, behind the byte that says so in a game that packs differences
    uint8_t inputs[CONSENSUS_PLAYERS][CONSENSUS_INLINE];
    uint8_t sizes[CONSENSUS_PLAYERS] = {0};
    const uint32_t before = room->past ? 1u : 0u;
    const bool checkpoint = room->replayed % CONSENSUS_CHECKPOINT_INTERVAL == 0;
    for (uint32_t p = 0; p < room->players; p++) {
        const uint64_t bit = consensus_bit(p);
        if (!(active & bit)) continue;
        const bool own = !from || (hand->taken & bit);
        const uint8_t *bytes = own ? hand->wire[p] : from->held[p];
        const uint32_t size = own ? hand->sizes[p] : from->sizes[p];
        if (!size || (!own && (from->row.late & bit) && !(hand->returned & bit))) {
            late |= bit;
            continue;
        }
        inputs[p][0] = 0;
        memcpy(inputs[p] + before, bytes, size);
        sizes[p] = (uint8_t)(before + size);
        if (!checkpoint && !(changed & bit) && room->prev_len[p] == sizes[p] && !memcmp(room->prev_wire[p], inputs[p], sizes[p])) same |= bit;
    }
    hand->returned = 0;
    if (late) {
        flags |= 2u;
        hand_put_mask(room, &w, late);
    }
    if (same) {
        flags |= 4u;
        hand_put_mask(room, &w, same);
    }
    for (uint32_t p = 0; p < room->players; p++) {
        if (!sizes[p] || (same & consensus_bit(p))) continue;
        purr_write_u8(&w, sizes[p]);
        purr_write_bytes(&w, inputs[p], sizes[p]);
    }

    const uint32_t commands_at = w.size;
    purr_write_u8(&w, 0);
    const uint32_t commands = hand_put_commands(hand, &w, active, first);
    if (commands) flags |= 8u;
    else w.size = commands_at;
    if (w.overflow || events.overflow) return hand_says(hand, "This tick has more in it than a room's can hold.");
    if (commands) hand->row[commands_at] = (uint8_t)commands;
    hand->row[flags_at] = flags;
    hand->row_size = w.size;
    return true;
}

int purr_consensus_hand_tick(purr_consensus_hand *hand, uint64_t *hash)
{
    purr_client *c = hand->play.client;
    consensus_client *room = c->consensus;
    if (hand->failed || room->ended) return hand->failed ? -1 : 0;
    hand->failed = true; // Unless it all works out
    if (room->replayed == room->limit) {
        hand_says(hand, "The match is as long as one can be.");
        return -1;
    }
    if (!hand_follow(hand) || !hand_write(hand)) return -1;
    hand->play.rows = (purr_reader){hand->row, hand->row_size, 0, false};
    if (!room->seeded) {
        pending_frame opened;
        if (consensus_decode(c, &hand->play.rows, true, 0, NULL, &opened)) {
            consensus_keep(&room->first, &opened);
            consensus_seed(c);
        }
    }
    const int step = room->seeded ? purr_consensus_playback_next(&hand->play, hash) : -1;
    if (step != 1 && !room->ended) {
        hand_says(hand, "This build refused the tick.");
        return -1;
    }
    // What a seat's input has of movement is the tick's just run, and not the next one's again
    const purr_game *g = c->game;
    for (uint32_t p = 0; (g->clear_movement || g->spend_input) && step == 1 && p < room->players; p++) {
        if (!(hand->taken & ~hand->gone & consensus_bit(p))) continue;
        if (g->clear_movement) g->clear_movement(hand->inputs + (size_t)p * g->input_size);
        else g->spend_input(hand->inputs + (size_t)p * g->input_size);
        if (!hand_pack(hand, p)) return -1;
    }
    hand->failed = false;
    purr_sha256_add(&hand->rows, hand->row, hand->row_size);
    return step == 1;
}

purr_consensus_hand_state purr_consensus_hand_said(const purr_consensus_hand *hand)
{
    const consensus_client *room = hand_room(hand);
    return (purr_consensus_hand_state){.ticks = room->replayed, .active = room->active, .taken = hand->taken,
        .rejoined = hand->play.rejoined, .finished = room->ended, .over = hand->over, .row = hand->row, .row_size = hand->row_size};
}

void purr_consensus_hand_digest(const purr_consensus_hand *hand, uint8_t digest[32])
{
    purr_sha256 rows = hand->rows;
    purr_sha256_end(&rows, digest);
}

const char *purr_consensus_hand_error(const purr_consensus_hand *hand)
{
    return hand->error;
}
