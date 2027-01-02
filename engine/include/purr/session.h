#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/events.h"
#include "purr/entity.h"
#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/player.h"
#include "purr/shard.h"
#include "purr/simulation_parts.h"

// Sessions: how a machine takes part in a match.
//
// A server runs the match. It ticks the one true world with the inputs players
// send, and sends every player each tick: whose input changed and to what,
// players joining and leaving, and a hash of the world after it.
//
// A client predicts. It runs a few ticks ahead of the server, so its inputs
// reach the server in time, with its own input straight away and, for everyone
// else, their last one: for a while (purr_client_desc.guess_seconds), then as
// if they'd let go. It keeps a snapshot of each tick from the last one the
// server confirmed (the verified world) to the one it predicted. A tick that
// arrives as it was predicted only has its hash checked; one that went
// otherwise runs on the verified world, and the ticks after it run again. A
// hash that differs means the client went wrong somewhere, and it asks for the
// world again: the server sends the hashes of its world's pages, and then the
// pages the client's own world lacks (purr/delta.h).
//
// With client_state callbacks, each player instead receives its permitted
// entity/component projection and filtered inputs. Every tick verifies that
// projection. A mismatch requests the exact historical endpoint, compressed
// against its last verified canonical bytes; adopting it replays prediction
// without counting an exceptional resync. Command payloads stay on the server
// in this mode, and permitted authoritative lifecycle journals carry their
// actual event-time state to local listeners.
//
// A player joining gets the server's world, whole, then plays on from there,
// and a cookie: coming back with it, the player gets their PlayerID back. If
// the server still has them connected, the new connection takes over with no
// events; if they'd left, PlayerJoined comes again, with the same PlayerID.
// Single-player and hosting are the same: a server and its own player on one
// machine, over a loopback transport (purr_session).
// Connected packets in both directions prove that cookie and the current
// connection attempt. A HELLO from the same address cannot replace a connection
// without its cookie or a matching trusted admission identity. A client that
// lost its cookie must wait for that address's old connection to time out.
// Cookies prevent blind source-address spoofing; they are bearer credentials,
// not UDP encryption or protection against a peer observing/modifying the path.
//
// Host migration (purr_game.host_migration): the server tells its players
// where to meet when it goes, its room and the room's key, and the digests of
// every player's cookie (SHA-256, so none can be worked back from them). When
// the server leaves or stops answering, its players go to the room: one takes
// the match over from the last tick it verified (purr_session_take_over), and
// the others join it again, as the same players, since it knows their
// cookies' digests, getting only what their last worlds lack of its world.
// The server's player leaves the match. Nothing else
// changes hands: what the server kept of its own, the others never had.
// This handover is disabled for games with client_state: a permitted partial
// world cannot become an authoritative server, and private state is never sent
// to make it eligible. Source-code reload uses purr_session_migrate separately.
//
// A match whose last scene unloads, when Main is local, ends: the server stops
// ticking and tells every player, who go offline with PURR_DISCONNECT_ENDED.

// How a game's clients keep up with the match (settings { prediction = ...; }).
// Purr's Prediction has the same values.
typedef enum purr_prediction {
    // Clients predict ahead, with no input delay: their own input applies at
    // once, and other players' are guessed. When running the predicted ticks
    // again would cost more than a frame's budget, a client delays its input a
    // tick at a time, predicting less, until it fits; it takes the delay back
    // when there's room.
    PURR_PREDICTION_ROLLBACK,
    // Clients never predict: their inputs are delayed so every player's reach
    // the server before its tick, and clients run ticks as the server confirms
    // them, as many ticks behind as that takes. Nothing is ever run again, so
    // the simulation runs once on every machine, at the cost of input delay.
    PURR_PREDICTION_DELAY,
    // Predict this player's owned entities and descendants; others stay confirmed.
    PURR_PREDICTION_OWNED,
} purr_prediction;

typedef struct purr_view_time {
    int32_t tick; // Upper endpoint; the presented time is tick - 1 + alpha.
    float alpha;
    bool valid;
} purr_view_time;

// How a player's own run of a match came out for the entities it changed since a world both machines have, told in a
// few bytes (purr_game.client_changes_sums): a sum for each of `count` groups of them (a power of two), an entity's
// group by its identity. Where two machines' sums of a group are the same, every entity of it came out the same.
#define PURR_CLIENT_GROUPS_MOST 256u
typedef struct purr_client_sums {
    uint32_t count;
    uint16_t of[PURR_CLIENT_GROUPS_MOST];
} purr_client_sums;

// What a session needs from a game. purrc generates it as purr_game_api in
// <game>.h; games without an input have no input functions.
typedef struct purr_game {
    float max_rewind; // Finite seconds of collider history; 0 disables it.
    purr_view_time (*view_time)(const void *input);
    void (*set_view_time)(void *input, purr_view_time time);
    int32_t (*world_tick)(const void *world); // World Time.tick, for mapping session view_time after purr_session_rewind.
    uint64_t hash;            // Generated layout identity, also used by hot reload.
    // Simulation compatibility: 32 bytes, a generated game's in its <name>_identity.c (purr_game_identity), alone,
    // so a change of it compiles that file and no other. NULL for handwritten game tables, which go by `hash`. Read
    // it through purr_game_simulation
    const uint8_t *simulation;
    // What `simulation` is made of, part by part, and this build's names in it (purr/simulation_parts.h): a server
    // refusing a join because the builds differ sends its parts, and the joiner says which part differs
    // (purr_simulation_difference). In <name>_identity.c too; NULL for a handwritten table, whose refusal names none.
    const uint8_t *simulation_parts;
    const char *simulation_names;
    uint32_t world_size;      // sizeof(purr_world): a world starts as that many zeros
    uint32_t input_size;      // sizeof(purr_input), or 0
    // The most write_input or write_input_delta writes. An input goes whole in one datagram, so a match is played
    // only on a network that has room for it (purr/net.h's purr_input_room; purr_session_input_fits)
    uint32_t max_input_bytes;
    uint32_t start_size;      // sizeof(purr_start)
    // Where in a purr_start its opening is, the size (4 bytes), which player says it (4 bytes, from 0) and then its
    // commands, and the most bytes of those: 0 for a game whose starts take none. A Consensus room's every machine
    // starts with its creator's
    uint32_t start_opening, opening_bytes;
    // Clears the world and starts the match: `start` is a purr_start, the scene
    // it starts in, or NULL for Main. `seed` is the match's (Time.seed, its
    // low 31 bits), which a game without one ignores (see `seeded`).
    void (*start)(void *world, float dt, const void *start, uint32_t seed);
    // Runs a tick, on `jobs`' threads (purr/jobs.h), or NULL for this one's.
    void (*tick)(void *world, const purr_jobs *jobs);
    // Preparation runs between committed ticks, on an independent world.
    // These callbacks are supplied together; NULL means no preparation.
    bool (*prepare_pending)(const void *world);
    void (*prepare)(void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *events);
    // Enumerates locally completed scene instances. A zero entity ends it.
    // Readiness reports use the game's normal authenticated command channel.
    purr_entity (*prepared_scene)(const void *world, uint32_t ordinal);
    uint32_t (*prepared_command)(purr_entity scene, uint8_t *out, uint32_t capacity);
    // The same, recording into `events` what the tick sent that the game's
    // local handlers hear (purr/events.h): the events, each with what its
    // handlers read, beside the world and never in it. The world comes out
    // the same as from `tick`. NULL: the game has no local handlers of the
    // match's events, and nothing is recorded for it.
    void (*tick_events)(void *world, const purr_jobs *jobs, purr_event_log *events);
    // Records Shown for each listener whose required component state is
    // available in world but not had (NULL: all of it), in world order.
    // Joining or receiving an existing entity never invents EarlySpawned. A host
    // ticking a world itself calls this once after starting and delivers the
    // log to local state as it does a tick's. NULL: no Shown listeners.
    void (*hear_arrived)(const void *world, const void *had, purr_event_log *events);
    // The same as start, recording into `events` what the start sent that the game's local handlers hear, as
    // tick_events records a tick's: the world comes out the same. A server with a player on its machine starts so
    // (purr_server_desc.local_first). NULL: no local handler hears an event a start can send other than an entity's
    // lifecycle and availability.
    void (*start_events)(void *world, float dt, const void *start, uint32_t seed, purr_event_log *events);
    // Of what start_events recorded, the events other than an entity's lifecycle and availability that went to the
    // world or to an entity `world` still has, with the rows their handlers read, into `events`: what a player whose
    // first world is `world` hears of the start, after hear_arrived's. Set with start_events.
    void (*hear_start)(const void *world, const purr_event_log *start, purr_event_log *events);
    // Records Changed for each field local handlers watch that isn't the same in `world` as in `had`, of what both
    // have, in world order: what a player hears of a world a debugger's edit made, when it comes in place of the one
    // it has (purr_session_edit). NULL: no local handler watches a field.
    void (*hear_changed)(const void *world, const void *had, purr_event_log *events);
    // Optional client projections. Equal permitted values encode identical
    // bytes, independently of heap offsets and archetype row placement. Bytes
    // belong to the caller (free). Loading installs an independently owned,
    // partial simulation world; no hidden values may be encoded or hashed.
    // These three callbacks are supplied together, or all NULL for ordinary
    // deterministic whole-world networking.
    // What a recipient is told of the match's waiting tasks is the last thing
    // in the bytes, with how many bytes that is after it (4 of them, little
    // end first): a player whose world has every permitted value can have
    // other waits than it's told, so a base two machines share is a
    // projection up to there. client_hash is of the values alone.
    uint8_t *(*client_state)(const void *world, purr_player_id recipient, uint32_t *size);
    bool (*load_client_state)(void *world, const uint8_t *data, uint32_t size);
    uint64_t (*client_hash)(const void *world, purr_player_id recipient);
    // Optional, with them: `world` was loaded from `had` (load_client_state
    // or this) and is as it was loaded; it becomes what loading `data` would
    // make it, its values alike, keeping as they are the singletons and
    // archetypes whose bytes are the same in both. False, with the world as
    // it was, for bytes it refuses, as load_client_state's. A lone player's
    // client takes the server's projection every tick this way.
    bool (*reload_client_state)(void *world, const uint8_t *data, uint32_t size, const uint8_t *had, uint32_t had_size);
    // Optional: client_hash for `count` recipients at once, into `out`, the
    // same values; what's alike for them all is worked out once. The server
    // asks for every player's after each tick, with its threads handed to the
    // caller's (purr_loops_enter, purr/jobs.h), which the call may share its
    // work out on (its parallel loops): the same values either way.
    // `world_hash`, when supplied, is the whole-world hash of this exact
    // state. Only the repair journal uses it. Other callers may pass NULL.
    void (*client_hashes)(const void *world, const purr_player_id *recipients, uint32_t count, uint64_t *out,
                          const uint64_t *world_hash);
    // Optional: whether entities came into each recipient's sight (a
    // visibility group's audience gained them) in the checks of `world`
    // (client_hashes) since this was last asked: what a recipient's own run
    // of a tick can never have, so a repair it then asks for is of a view
    // arriving, not of a tick it got wrong. Said of more recipients than it's
    // true of at times, never of fewer. NULL: never said.
    void (*client_came)(const void *world, const purr_player_id *recipients, uint32_t count, bool *out);
    // Optional, together: a repair that costs what changed for a recipient,
    // not what it has. `client_changes` compares two worlds of one match
    // (`lineage`: the world the match ticks, whose kept hashes both share) as
    // `recipient` may have them: a plan naming the entities whose permitted
    // values differ or that came into its sight and those that left it;
    // `now`, what a projection starts with and those entities' records; and
    // `was`, the same of `base`. Each is written into the caller's writer
    // from its start, growing it, so room it already has is used again (the
    // bytes stay the caller's); false where it can't be made. `changed_size`
    // is how much of `now` is entities the recipient already had. The
    // recipient makes `was` again from the world it confirmed
    // (`client_changes_base`), so `now` goes as what differs from it, and a
    // copy of that world takes the plan and `now` (`apply_client_changes`):
    // false, with the world in no state to keep, for bytes that aren't one.
    // `client_changes` is called on several threads at once, for several
    // recipients of one match, outside its ticks and checks: no call writes
    // what another reads. NULL: repairs go as whole projections (client_state).
    //
    // `rows` is about how many entities the recipient says it has
    // (`client_rows`, of the world it confirmed): a plan names an entity by as
    // few bytes as tell it from that many. Never the server's own count, whose
    // hidden entities the length of a name would tell of.
    //
    // `own`, where it isn't NULL, is what the recipient says its own run from
    // `base` to `world`'s tick came to: the entities of a group whose sum is
    // the same here are left out of all three, and `apart`
    // (PURR_CLIENT_GROUPS_MOST / 8 bytes) has a bit for each group that isn't.
    // `ends`, where it isn't NULL, receives each record's byte end, archetype and kind for record-level packing.
    bool (*client_changes)(const void *world, const void *base, const void *lineage, purr_player_id recipient,
                           uint64_t rows, const purr_client_sums *own, uint8_t *apart, purr_writer *plan, purr_writer *now,
                           purr_writer *was, uint32_t *changed_size, purr_writer *ends);
    uint64_t (*client_rows)(const void *world);
    uint8_t *(*client_changes_base)(const void *world, purr_player_id recipient, const uint8_t *plan, uint32_t plan_size,
                                    uint32_t *size, purr_writer *ends);
    bool (*apply_client_changes)(void *world, const uint8_t *plan, uint32_t plan_size, const uint8_t *now, uint32_t now_size,
                                 const uint8_t *was, uint32_t was_size);
    // Optional, with them: the recipient's side of `own`. The sums of its own
    // world against the one it confirmed (`base`), in no more groups than
    // `sums->count` says as it's called; and a copy of its own world with the
    // groups marked `apart`, and what every such repair has, put back as
    // `base` has them, which apply_client_changes then takes the server's plan
    // over. False where they can't be made, the world in no state to keep.
    bool (*client_changes_sums)(const void *world, const void *base, purr_player_id recipient, purr_client_sums *sums);
    bool (*client_changes_back)(void *world, const void *base, purr_player_id recipient, const uint8_t *apart, uint32_t groups);
    // Optional, after them: in the world that came of it, ends the waits of the
    // recipient's own run (`own`) that client_changes_back can't tell are wrong.
    void (*client_doubt_waits)(void *world, const void *own, const void *base, purr_player_id recipient);
    // A game whose match code uses the server's store (Storage.Load, List): what
    // a load or a listing found, a PURR_STORED_MESSAGE (purr/storage.h), for the
    // coming tick, which sends its Loaded or Listed event (or, for an answer a
    // match task waits for, hands it to the task). The server calls it as it runs the tick,
    // clients as they apply its frame, and a replay as it makes the tick
    // again. False when the bytes aren't one, or what they answer is nobody's
    // (a task that has ended), which changes nothing. NULL: the game loads
    // nothing.
    bool (*stored)(void *world, const uint8_t *data, uint32_t size);
    // A game whose match tasks await a load or a listing (`await
    // Storage.Load(key)`): asks again, of the store bound to `world`
    // (purr_storage_bind), what its waiting tasks wait for, in the order they
    // started. The server calls it once it has taken a world whose answers on
    // their way aren't coming (a rewind's, a match it goes on with), so those
    // tasks are answered in a later tick rather than never. NULL: no task waits.
    void (*stored_again)(void *world);
    // Restrict a copied slot input before sending it to this recipient.
    void (*filter_client_input)(const void *world, purr_player_id recipient, uint32_t slot, void *input);
    // The same for all max_players + 1 contiguous input_size slots at once;
    // the server slot is last. Preferred over the single-slot callback when
    // supplied, so visibility policy can inspect entities once per recipient.
    void (*filter_client_inputs)(const void *world, purr_player_id recipient, void *all_slots);
    // Optional, with it: which input slots each of `count` recipients may
    // have, at once, max_players + 1 bytes each (1: the slot's input, 0: it
    // reads as `none`, input_size bytes, as filter_client_inputs writes).
    void (*client_input_masks)(const void *world, const purr_player_id *recipients, uint32_t count, uint8_t *allowed,
                               void *none);
    // Entities permitted in had that actually died, rather than becoming
    // hidden. NULL out/zero capacity asks for the count.
    uint32_t (*client_destroyed)(const void *world, const void *had, purr_player_id recipient,
                                 purr_entity *out, uint32_t capacity);
    // Local availability transitions, with permitted genuine destructions
    // distinguished from concealment. Never changes match simulation.
    void (*hear_visibility)(const void *world, const void *had, const purr_entity *destroyed,
                            uint32_t destroyed_count, purr_event_log *events);
    // One authoritative tick, recording permitted genuine lifecycle events
    // into a max_players-sized array at their actual event-time state, and,
    // with `all`, everything the tick sent, as tick_events records it: what
    // the local handlers of the server's own machine hear, as it sees the
    // whole match.
    void (*tick_client_events)(void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *all);
    // Check received record kinds, typed payload spans and listener masks
    // before local handlers can interpret them. Outputs the log's build/count.
    bool (*check_client_events)(const uint8_t *data, uint32_t size, uint32_t *build, uint32_t *count);
    // Optional, with tick_client_events: a client's own run of a tick,
    // recording into `own` what that records for `player`, and into `all`
    // what tick_events does. Where the client's world has all the tick used
    // the two journals are the same bytes, so the server sends a hash of its
    // own in place of it, and the client delivers the one it made itself.
    void (*tick_own_events)(void *world, const purr_jobs *jobs, purr_player_id player, purr_event_log *own,
                            purr_event_log *all);
    // Optional: what a journaled record's `same` comes to from its event's
    // fields, which is then left out of a journal sent; 0 where it can't be
    // told from the record.
    uint64_t (*client_event_same)(const purr_heard *heard);
    // Optional, with check_client_events and client_event_same: leaves of a record a tick made, rows (PURR_HEARD_ROWS)
    // too, what handlers that wait for confirmation take of it, as it's sent to another machine, and false where none
    // of them takes any. A player who's sent the world again gets those of the ticks it never ran with it.
    // NULL: the game has no such handler, and nothing is recorded for that.
    bool (*verified_event)(purr_heard *heard);
    // Some of them are the game's own code, whatever a program that hears events of it says (purr_embed_hears_verified).
    bool waits_for_verified;
    // A snapshot: `to` becomes `from`, sharing its pages until one of them
    // changes. The hash covers what's in use, and only reads what changed since
    // it was last taken. Any change changes both of its halves (purr_hash_finish
    // does that): a server's ticks are sent with the upper one alone. So with
    // client_hash.
    void (*copy_world)(void *to, const void *from);
    uint64_t (*hash_world)(const void *world);
    // The same hash, with the pages that changed since the last one hashed on
    // `jobs`' threads first (purr/page.h), where that's megabytes: what a
    // session with threads calls after a tick, never during one. NULL for a
    // game without one, and `hash_world` then.
    uint64_t (*hash_world_on)(const void *world, const purr_jobs *jobs);
    // Lets go of what a world has, before its memory goes; NULL for worlds of
    // plain data.
    void (*free_world)(void *world);
    // Says that nothing changes `world` until it's let go of (free_world) or
    // another is copied over it (copy_world): a server's kept ticks. Its hash
    // is then worked out once, however many players' repairs it's the base of.
    // NULL where the game's hash keeps nothing.
    void (*freeze_world)(const void *world);
    // The world as bytes, to carry it over to another build: written into
    // `out` when they fit in `capacity` (NULL to ask), and how many there are.
    // Unpacking makes a world from them, false if they aren't one.
    uint32_t (*pack_world)(const void *world, uint8_t *out, uint32_t capacity);
    bool (*unpack_world)(void *world, const uint8_t *data, uint32_t size);
    // The world as a delta (purr/delta.h), to send it: what differs from
    // `base`, a world the receiver has too, or from the receiver's own world,
    // which lacks the pages `need` says, or neither: all of it. The bytes are
    // to free(). Unpacking makes `world` from them and the base they were made
    // from (NULL for none, never `world`): false if they don't make the world
    // they say.
    uint8_t *(*pack_delta)(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets,
                           uint32_t *size);
    bool (*unpack_delta)(void *world, const void *base, const uint8_t *data, uint32_t size);
    // The hashes of a world's pages (bytes to free()), and which of them
    // `base` lacks, into `out`: its size, as much as fits in `capacity`, past
    // which it lacks the rest. NULL: worlds always go whole.
    uint8_t *(*hash_pages)(const void *world, uint32_t *size);
    uint32_t (*need_pages)(const void *base, const uint8_t *hashes, uint32_t size, uint8_t *out, uint32_t capacity);
    void (*player_joined)(void *world, purr_player_id player);
    void (*player_left)(void *world, purr_player_id player); // Lets go of the player's input, too
    // Before a player_joined: `player` is somebody else than whoever had that number, so their join isn't a return
    // (PlayerJoined.rejoined). The world remembers who was in it, and what it can't tell is this: a full match gives
    // the number of the one away the longest to a new player. NULL: the game keeps nobody.
    void (*player_replaced)(void *world, purr_player_id player);
    // What the host's network calls `player` (purr_transport.number; purr_session_number for the host's own), for a
    // game that keeps it in its world, where every machine reads it with the match: before the PlayerJoined it
    // comes with, on the tick the server picks, and again when the host says another. 0: the network has none for
    // it. NULL: the game keeps none, and a match's frames carry none.
    void (*player_numbered)(void *world, purr_player_id player, uint32_t number);
    void (*set_input)(void *world, purr_player_id player, const void *input);
    void (*set_server_input)(void *world, const void *input);
    uint32_t (*write_input)(const void *input, uint8_t *out, uint32_t capacity); // Bytes written, 0 if it didn't fit
    bool (*read_input)(const uint8_t *data, uint32_t size, void *input);
    // The same as what differs from `previous`, field by field: an input that
    // changed little takes a few bits. NULL: inputs always go whole.
    uint32_t (*write_input_delta)(const void *input, const void *previous, uint8_t *out, uint32_t capacity);
    bool (*read_input_delta)(const uint8_t *data, uint32_t size, const void *previous, void *input);
    // Optional: the same four into a shared bitstream, so several inputs pack
    // back to back with no byte padding or length prefix between them.
    void (*write_input_bits)(const void *input, purr_bits *b);
    void (*read_input_bits)(purr_bits *b, void *input);
    void (*write_input_delta_bits)(const void *input, const void *previous, purr_bits *b);
    void (*read_input_delta_bits)(purr_bits *b, const void *previous, void *input);
    // A slot's input as the world keeps it: players' by index, then the
    // server's (the slot after the last player's: purr_game_players). What
    // ticks' inputs go as deltas from.
    void (*world_input)(const void *world, uint32_t slot, void *input);
    // Optional, with world_input: gives `slot`'s input in a world a tick has run what no code of the match reads of
    // `input`, and leaves the rest. The camera of a game that only its views and replays see through is that: it's
    // another in every tick of a player who walks, and no tick goes otherwise for it. So a client that guessed all the
    // rest right keeps the ticks it predicted, with this in them. NULL: a tick can go by all there is of an input.
    void (*give_unread)(void *world, uint32_t slot, const void *input);
    // Optional: passes `input` through the same repair and Sanitize that
    // set_input runs on an incoming input, in place. NULL: the engine does not
    // check whether what the world holds comes back the same through Sanitize,
    // and tells inputs as they were sent.
    void (*sanitize_input)(void *input);
    // What the game reads of an input as movement, which adds up between two inputs and goes into one tick: its
    // [Accumulate] fields, and the mouse's, the scroll wheel's, the pointer's and the fingers' movement. A tick takes
    // it out of the input of a slot it was given none for, whose other fields stay as they were, so a tick whose input
    // came too late doesn't turn a player again by what they moved before. spend_input does the same to `input`. For one
    // as it was sent, false: an input equal to what's left still has to be given to the world. The game's Sanitize saw the
    // movement and may have changed other fields by it, or puts movement of its own in what it's given. NULL: the game
    // reads no movement, and a tick keeps an input as it was.
    bool (*spend_input)(void *input);
    // Optional, with spend_input: takes the movement out of `input` without
    // checking Sanitize, for an input the world already holds (what a tick
    // given none leaves it as). NULL: spend_input is used.
    void (*clear_movement)(void *input);
    // Adds the movement in `missed` to `input`'s: what a client whose input came too late for its tick does with the
    // next one it samples, so no movement is lost and none counts twice. NULL with spend_input.
    void (*owe_input)(const void *missed, void *input);
    // What a player can press: the bools of an input and the devices' buttons the game reads, each with a number under
    // `presses`. Not the bools that add up, which are movement, nor those marked [Absolute], which say what is and not
    // that it was pressed. A press that reached the match too late in all its ticks is made once more by the client that
    // sampled it, for one tick. pressed() sets in `down` the bits of those that are down in `input`, 64 to a number, and
    // press() turns those of `turned` over: up where they're down, and down where they're up. 0 and NULL: none.
    uint32_t presses;
    void (*pressed)(const void *input, uint64_t *down);
    void (*press)(void *input, const uint64_t *turned);
    // What a client's guess comes to once it has gone on long enough
    // (purr_client_desc.guess_seconds): every slot's input but `keep`'s as if
    // its player had let go, each field back to its default but those the
    // game marks [Absolute], and with no button going up for it. True if that
    // changed any of them. Only ever on a predicted world: the server's
    // inputs, and a confirmed tick's, are what was sent. NULL: no default
    // let-go step; predict_inputs can still adjust guesses each tick.
    bool (*let_go_inputs)(void *world, const purr_player_set *keep);
    // Adjust guessed inputs before each predicted tick, excluding keep's
    // real samples. No invented button edges. True if any input changed,
    // so confirmation replays that tick instead of reusing its guess.
    // NULL: guesses keep their previous values until let_go_inputs.
    bool (*predict_inputs)(void *world, const purr_player_set *keep);
    // Mark the rows left to confirmation with purr_far and select the work
    // needed by the rest. Range uses positions, Owned uses ownership. True
    // when the predicted tick can omit rows or whole systems, so the client
    // runs it again at confirmation. NULL predicts everything.
    // `near`, unless it's NULL, gets the players who own something that isn't
    // tagged: nobody else's input can change what those ticks run. Everyone,
    // in a game whose code asks for any player's.
    bool (*predict_far)(void *world, purr_player_id player, purr_player_set *near);
    // Whether a confirmed world is the predicted one of the same tick but for
    // what that left out as far. Compare live rows by key, the effects of
    // commands, singletons, tasks, the inputs of the server and of
    // the players in `near` (predict_far's), and reachable heap values. Skip
    // far rows' private tasks and anchors, and packages'
    // [Native] fields, which are C's own. With predictionRange, values of
    // what is in the outermost tenth of the range in both may differ, if
    // it is no farther apart in the two than a hundredth of the range: they
    // are put right as the predicted ticks run again for their age, within
    // a quarter of a second (half a one where that takes some frames). The
    // ticks after it may take it farther off until then. Never anything the
    // player owns. Then the predicted ticks after it can stand (play). Ignore singleton values unused by selected code. NULL with predict_far.
    bool (*near_same)(const void *predicted, const void *confirmed, const purr_player_set *near, purr_player_id player);
    // Brings the singletons near_same ignored up to date in `later`, a predicted tick after `predicted` that stands. False
    // when `later` used one that changed: it has to run again. Asked of those ticks in order. NULL: none to bring.
    bool (*near_carry)(void *later, const void *predicted, const void *confirmed);
    // Commands are bounded, copied wire values. Checking only decodes them,
    // and says which channel the command's type is in: 0, the default, one
    // of the game's own (1 to command_channels - 1), or
    // PURR_COMMAND_UNORDERED. Dispatch records one for this tick, with the
    // connection's sender, and advances its channel's sequence; `channel` has
    // to be the bytes' own. Sequences are world state, a player's per
    // channel: snapshots, hashes and migration keep them, even when the
    // game's handler chooses to do nothing. An unordered command has an id
    // of its own in place of a sequence, which the world keeps a window of
    // (PURR_COMMAND_WINDOW, the last ids applied) to apply each exactly once:
    // command_sequence gives the highest applied, and command_applied
    // whether an id was, or is too old to tell. NULL where the game has no
    // unordered command.
    bool (*check_command)(const uint8_t *data, uint32_t size, uint32_t *channel);
    uint32_t (*command_sequence)(const void *world, purr_player_id player, uint32_t channel);
    bool (*command)(void *world, purr_player_id sender, uint32_t channel, uint32_t sequence, const uint8_t *data,
                    uint32_t size);
    bool (*command_applied)(const void *world, purr_player_id player, uint32_t id);
    // Whether a command is one a server takes from its own machine alone, and drops from any other player: the game's
    // [HostOnly]. The machine says it by itself (purr_session_send_host_command), with no player for its sender, so it
    // can while nobody plays on it: `command` takes one from {0}, in no player's order. NULL: the game has none.
    bool (*host_command)(const uint8_t *data, uint32_t size);
    // In a match that hides state (client_state), a player's machine runs the commands about what it sees, and the
    // server alone the others. Of each of `count` players (not the one with the whole match): whether they may have
    // this one, going by the world before the tick it's in and the one after. A player's world keeps none but its
    // own sequences, so `command` takes any of another player's there; and with no bytes (`size` 0), its own that
    // the server alone ran, whose sequence it counts. Required with client_state and commands, NULL without.
    void (*command_runs)(const void *before, const void *after, const uint8_t *data, uint32_t size,
                         const purr_player_id *recipients, uint32_t count, bool *seen);
    // With commands: `to`'s record of which of each player's commands are in
    // it (command_sequence's, command_applied's) becomes `from`'s. A
    // debugger's rewind (purr_session_rewind) keeps the match's, so no
    // command is lost or runs twice, however far back it goes.
    void (*keep_commands)(void *to, const void *from);
    // How many channels its commands are in, the default counted: 0 for 1
    uint32_t command_channels;
    // Whether the match has finished explicitly or its last scene unloaded
    // with a local startup. NULL: it never ends by either mechanism.
    bool (*ended)(const void *world);
    // A development build's purr_endless_why (purr/endless.h): why the match has to stop, as code of its never came to an
    // end, or NULL. Asked after each update. NULL in a release build
    const char *(*endless)(bool forget);
    // The match's result as `world` has it, the fields the game marks [MatchResult]:
    // JSON in UTF-8, an object (or `null`, of a struct that may be none), a player in
    // it as purr_json_add_player writes one. How many bytes that is, written to `out` where `capacity` holds them all.
    // NULL: the game marks none. It is the match's outcome once `ended`, and before that how the match stands.
    uint32_t (*match_result)(const void *world, uint8_t *out, uint32_t capacity);
    // Starting a match calls no C but what comes with purr, and its start holds no text or lists: a
    // machine joining a match can start it too, and be sent only what the
    // match's world has that the one it started lacks.
    bool pure_start;
    // The identity of the pack its assets are read from (purr_pack_digest), which tells two machines that have the same
    // one that a list of it needn't be sent. The game says it, as a game in a library of its own (the editor's, purr
    // run's) has the engine it read the pack with there, beside the one this session is in. NULL for one with no assets
    void (*pack_digest)(uint8_t digest[32]);
    // The world has a seed, Time.seed: the game reads it, or has generators
    // (Random) the engine seeds from it. A server picks one for each match it
    // starts, from its desc's `entropy` or else its `seed`, and tells the
    // players who start the match themselves (pure_start). A game without one
    // starts the same whatever the seed, and nothing is picked or sent for it.
    bool seeded;
    // Local handlers hear events the match's ticks send other than EarlySpawned,
    // Destroyed, Shown and Hidden. With client_state, a player hears those
    // only from its own run of each tick, as they aren't journaled
    // (tick_client_events).
    bool hears_match_events;
    // Only games with an explicit finish stop predicting at an ended world.
    // The local prediction remains reversible until its tick is confirmed.
    bool uses_finish;
    // The game's settings (`settings { ... }`), 0 or NULL where it sets none
#define PURR_TICK_RATE_MOST 1000u // The most a tickRate, or what goes over it, can be
    uint32_t tick_rate;  // tickRate: what servers run its matches at, unless their desc says
#define PURR_TIMEOUT_DEFAULT 5u
#define PURR_TIMEOUT_LEAST 2u // An update counts a second of silence at most, so one long frame alone is never a timeout
#define PURR_TIMEOUT_MOST 3600u
    uint32_t timeout;    // timeout: seconds a machine waits for a silent one, unless its desc says. Each machine's own
    int32_t late_join;   // lateJoiners and lateJoinLimit (purr/player.h's PURR_LATE_JOIN_), 0 for PURR_LATE_JOIN_DEFAULT. Each machine's own
    const char *title;   // title: the game's name, unless the host says
    const char *app_id;  // appId: stable identity for this game's local saves
    bool host_migration; // Whole-world games only: another machine can take over a room's match.
    uint8_t prediction;  // prediction: how its clients keep up (purr_prediction)
    // earlyInputs: a player's input is told to the others as it reaches the server or the room's relay, which holds it
    // until its tick runs, so their guesses of it end that much sooner. Off, nobody can see one before that
    bool early_inputs;
    bool stats;          // stats: for a host to read; the standard host does nothing with it
    bool debug_views;    // debugViews: the same
    // ticksAlongsideViews: on the machine that runs the match, a tick runs beside the frame
    // (purr_session_desc.alongside), which the host asks its session for
    bool ticks_alongside;
    // maxPlayers: how many players its matches take, up to PURR_PLAYERS_MOST;
    // 0 for PURR_PLAYERS_DEFAULT. The world keeps an input for each, and the
    // server's after them, so it's part of the game's layout: its hash differs.
    uint32_t max_players;
    // A sharded game's (settings { shards = true; }): purr/shard.h. NULL for others.
    const struct purr_shard_game *shards;
    // The copy of the engine the game's code runs on, which is not the host's where the game is a library: what a host
    // sets for that code to find goes through it (purr/engine.h, purr_engine_of). NULL for a handwritten table, whose
    // code is in the program itself.
    const struct purr_engine *engine;
    // Add new entities and carry prediction into a tick reusing this set.
    // Returns true when existing tags stay valid for the following tick (Owned
    // returns false when `prev` is NULL or an Owner, parent, or row page changed).
    bool (*predict_born)(void *world, const void *prev, purr_player_id player, purr_player_set *near);
    // Retagging a predicted world can also need the confirmed birth clock.
    bool (*predict_ahead)(void *world, const void *confirmed, purr_player_id player, purr_player_set *near);
    // What the game's own filters (`predict` in .purr) say of each entity of a confirmed world, for `player`: kept beside the
    // world, where predict_far, near_same and what's drawn read it, and nowhere else. Once for each tick a client confirms:
    // a yes counts at once, a no after `hold` ticks of it. `before` is the last confirmed world asked, `ticks` before this
    // one, or NULL. A world that was asked already, or is the one a client's ticks were predicted in, is left as it is.
    // share_filters gives a copy of such a world the same answers, which copy_world doesn't, or takes them from it where
    // `confirmed` is NULL. filters_turned: whether an answer turned to yes in the last tick of `confirmed` and `predicted`
    // has what it's of left out. NULL without filters.
    void (*ask_filters)(void *confirmed, const void *before, purr_player_id player, uint32_t hold, uint32_t ticks);
    void (*share_filters)(void *copy, const void *confirmed);
    bool (*filters_turned)(const void *predicted, const void *confirmed, purr_player_id player);
    // Whether the confirmed world is just the predicted one: what that left out is the same too, nothing waits at the edge,
    // and running again from the confirmed one would leave out the same. Then the predicted ticks after it are as new as if
    // they had. NULL: can't say, and they run again for their age.
    bool (*near_whole)(const void *predicted, const void *confirmed, const purr_player_set *near, purr_player_id player);
    // Keeps in `*born` what `world`'s last `ticks` ticks made of what views ease: over what it kept of the same entities
    // for one tick, and beside it for more, as those aren't as they began any more. It makes `*born` when there is
    // something to keep, and lets it go for a NULL world. NULL where nothing is eased.
    void (*note_born)(const void *world, uint32_t ticks, void **born);
} purr_game;

// Whether players hear each other's inputs before their ticks run. Only who predicts the others has a use for them.
static inline bool purr_game_hears_early(const purr_game *game)
{
    return game->early_inputs && game->set_input && game->read_input && game->prediction == PURR_PREDICTION_ROLLBACK;
}

// A game's simulation identity: its 32 bytes, or 32 zeros for a table that has none (a handwritten one, which goes
// by its hash)
static inline const uint8_t *purr_game_simulation(const purr_game *game)
{
    static const uint8_t none[32];
    return game->simulation ? game->simulation : none;
}

// Shard messages a server takes into one tick (purr_server_inject): a crowd that crosses together comes together, as
// what comes a tick later didn't run that tick. Those of up to 16 KB go in the tick's frame, and past 16 KB in one tick
// the big ones wait for the next, as the rest does where the frame is full. A bigger one goes to every player first, as
// a big command does, and into a tick once they all have it, or half a second past what sending it takes.
#define PURR_SHARD_MESSAGES_PER_TICK 1024u
// What loads and listings of the store found (purr/storage.h) that a server takes into one tick, in a game whose
// players are sent projections: their frames carry none of it (what an answer changes reaches them as state), so
// nothing but the tick's own work bounds it, and a game that does a lot for each answer paces that itself. In any
// other game an answer is in the tick's frame, and a tick takes PURR_STORED_IN_FRAME.
#define PURR_STORED_PER_TICK 256u
#define PURR_STORED_IN_FRAME 64u
#define PURR_SHARD_MESSAGE_LIMIT (64u << 20)

// A command of up to PURR_COMMAND_BYTES goes in one datagram, as commands
// always did. A bigger one, up to PURR_COMMAND_LIMIT (a command with a
// List<byte> field, a file's bytes), goes as a numbered transfer in chunks,
// the way worlds go, paced under the input traffic, and lands in a later
// tick: the server sends its bytes to every player first, and puts it in a
// tick once they all have them, so no tick waits for a transfer.
// With client_state, uploads stay on the server and execute once complete;
// only permitted outcomes and sequence acknowledgements reach each client.
#define PURR_COMMAND_BYTES 1024u
#define PURR_COMMAND_LIMIT (4u << 20)
#define PURR_COMMAND_PENDING 32u // Pending per player, in each channel
// What becomes of a command as local code or another program sends it (purr/embed_game.h, `command`)
typedef enum purr_command_result {
    PURR_COMMAND_SENT,    // It waits for the session to take it
    PURR_COMMAND_OFFLINE, // This machine is in no match, or not in it yet
    PURR_COMMAND_FULL,    // PURR_COMMAND_PENDING of its channel wait already
    PURR_COMMAND_UNKNOWN, // Another program's: a type that's no command of this game
    PURR_COMMAND_SHAPE,   // ...bytes that aren't laid out as its value is
    PURR_COMMAND_TEXT,    // ...text that isn't UTF-8, a list cut short, or more than one command carries
    PURR_COMMAND_UNPLAYED, // This machine runs the match with no player of its own (purr_session_watches), and commands are players'
} purr_command_result;
#define PURR_COMMANDS_PER_TICK 16u
// Waiting on the sender's own machine, in each channel, for one of the pending ones to be done: a burst (a level's
// objects placed in one frame) goes out in order over the ticks after it. Past this many, or past this many bytes
// where there are more than PURR_COMMAND_PENDING, a command is refused, as one sent in a loop would never catch up.
#define PURR_COMMAND_QUEUED 4096u
#define PURR_COMMAND_QUEUED_BYTES (32u << 20)
#define PURR_COMMAND_CHANNELS_MOST 64u // Channels a game's commands can be in, the default counted
#define PURR_COMMAND_UNORDERED UINT32_MAX // The channel of a command with no order
#define PURR_COMMAND_WINDOW 64u // Unordered ids a world remembers applying, per player

// How many players a game's matches take. The server's input is the slot after
// the last player's.
static inline uint32_t purr_game_players(const purr_game *g)
{
    return g->max_players ? g->max_players : PURR_PLAYERS_DEFAULT;
}

// How many channels a game's commands are in: the default, and its own.
static inline uint32_t purr_game_command_channels(const purr_game *g)
{
    return g->command_channels ? g->command_channels : 1u;
}

typedef enum purr_session_state {
    PURR_SESSION_OFFLINE,    // In no match
    PURR_SESSION_CONNECTING, // Waiting for the server, then for its world
    PURR_SESSION_CONNECTED,  // Playing
} purr_session_state;

// Why a machine left a match. Purr's DisconnectReason has the same values.
typedef enum purr_disconnect_reason {
    PURR_DISCONNECT_LEFT,        // This machine left
    PURR_DISCONNECT_TIMED_OUT,   // The host stopped answering, or never did
    PURR_DISCONNECT_WRONG_BUILD, // The host runs another build of the game: the message says what differs
    PURR_DISCONNECT_SERVER_LEFT, // The host's machine left, which ended the match
    PURR_DISCONNECT_FAILED,      // It couldn't start: no network, a port in use, an address that isn't one, a room nobody has
    PURR_DISCONNECT_ENDED,       // The match ended: its last scene unloaded (purr_game.ended)
    PURR_DISCONNECT_KICKED,      // The host sent it away (purr_server_kick), with a message
    PURR_DISCONNECT_BANNED,      // The host sent it away and keeps it out for the rest of the match (purr_server_ban), with a message
    PURR_DISCONNECT_FULL,        // The match, or the server it's on, has no room left
    PURR_DISCONNECT_CLOSED,      // The match takes no new players (purr_session_close)
    PURR_DISCONNECT_DENIED,      // Who this player is wasn't accepted (purr_hosting_desc.authorize, purr_server_desc.identity)
} purr_disconnect_reason;

// What a player turned away reads where the server sent no words of its own: a sentence for _FULL, _CLOSED and
// _DENIED, "" for the rest.
const char *purr_disconnect_sentence(purr_disconnect_reason reason);

// A kick's message, with its NUL: up to 255 bytes of UTF-8, cut where a
// character starts.
#define PURR_MESSAGE_BYTES 256u

// `game`'s parts (purr_game.simulation_parts) as a refusal carries them, in at most `room` bytes: a list's entries
// that don't fit are left out and said to be, and `fixed_only` sends the part every build reads alike alone (to a
// HELLO of another protocol). The bytes written; 0 for a game with no parts, or room for less than its fixed part.
uint32_t purr_simulation_parts_write(const purr_game *game, uint8_t *out, uint32_t room, bool fixed_only);
// The sentence for a join refused because the host's simulation is another: which part differs, and what to do,
// from the host's parts (`theirs`, `size` bytes, as purr_simulation_parts_write wrote them; NULL or 0 for none) and
// `game`'s own. One sentence in `out`, NUL-ended, that begins "Different simulation".
void purr_simulation_difference(const purr_game *game, const uint8_t *theirs, uint32_t size, char out[PURR_MESSAGE_BYTES]);

// This machine's input for `tick`, into `input` (the game's input_size bytes).
// Clients call it once for each tick they run ahead, in order.
typedef void (*purr_sample_fn)(void *user, uint32_t tick, void *input);

// A presentation correction, at the tick and fraction last drawn. The worlds
// are valid only during the callback. A reset discards retained visual errors;
// its worlds can be NULL when there is no comparable presentation history.
typedef struct purr_view_correction {
    const void *before;
    const void *before_previous;
    const void *after;
    const void *after_previous;
    uint32_t tick;
    float alpha;
    bool reset;
    // From a shard beside the one this machine plays in (purr_client_set_beside):
    // only that world's own entities' errors count, and it never resets the rest.
    bool beside;
    // In a sharded match, every shard's of this update, this one among them: what is in this one now can have been
    // drawn from another. NULL for none.
    const struct purr_view_correction *shards;
    uint32_t shard_count;
    // The confirmed interval last drawn, for a row entering or leaving prediction.
    const void *verified;
    const void *verified_previous;
    float verified_alpha;
    // What the ticks run again since then made, as it was at the end of the tick that made it (purr_game.note_born): an
    // object `before` hasn't got is drawn from there. NULL for none.
    const void *born;
} purr_view_correction;

typedef void (*purr_view_correct_fn)(void *user, const purr_view_correction *correction);

// ---------------------------------------------------------------------------
// Server

typedef struct purr_server purr_server;

// Who a player that says hello is, as the host's program knows it (purr_server_desc.identity)
typedef enum purr_identity {
    PURR_IDENTITY_DENIED,  // Not let in: PURR_DISCONNECT_DENIED
    PURR_IDENTITY_KNOWN,   // Let in, as `identity` says: zero for anyone
    PURR_IDENTITY_WAITING, // Not known yet: the player is told to wait, and says hello again
} purr_identity;
typedef purr_identity (*purr_identity_fn)(void *user, uint32_t transport, purr_address peer, uint8_t identity[32]);

typedef struct purr_server_desc {
    const purr_game *game;
    uint32_t tick_rate;          // Ticks per second; 0 for the game's (purr_game.tick_rate), or else 60
    uint32_t timeout;            // Seconds of a player's silence before it drops them; 0 for the game's, or else 5
    float dt;                    // Time.dt; 1 / tick_rate when 0
    const void *start;           // The game's purr_start, or NULL: Main
    purr_transport transports[2]; // Where players connect from; the ones with no `send` are unused
    bool local_first;            // Players on transports[0] are on this machine: their input is the server's too
    uint32_t local_number;       // ...and what the host's network calls them (purr_game.player_numbered), 0 for nothing
    bool wait_for_first;         // Tick once the first player has joined, before anything happens without them
    // Hot reloading and host migration: the match goes on from this world (the
    // game's purr_world) instead of starting from `start`, with `players` in it
    // already (a purr_player_set). A player joining into one of their slots gets
    // no PlayerJoined; those who haven't come back in 20 seconds get
    // PlayerLeft. `leaving` went with the last server: PlayerLeft at the first
    // tick.
    const void *world;
    purr_player_set players;
    purr_player_set leaving;
    // Players the server before it had let in, whose join `world` hasn't: PlayerJoined runs as they come back, which they
    // may though it's closed. One who doesn't in 20 seconds was never in it.
    purr_player_set joining;
    // `world` is a saved match's, whose players nobody knows but by their numbers: whoever is given one it had is taken
    // to be who had it (PlayerJoined.rejoined), and this machine's player is the first of `players`. False: a player
    // it was played by comes back with a digest below, and whoever is given another's number is somebody new.
    bool saved;
    // Numbers given to somebody whose join hasn't run yet (purr_server_recovery.replaced)
    purr_player_set replaced;
    // Host migration: the digests of the players' cookies (as many as the game
    // takes players, 0 for none), which they come back with, those who left it too. NULL: none.
    const uint64_t *digests;
    const uint8_t (*identities)[32]; // Trusted same-release recovery metadata, or NULL.
    // Host migration and recovery: the players banned from the match
    // (purr_server_ban), whose `digests` (and `identities`) say who they are,
    // and their messages (as many as the game takes players; NULL: none).
    purr_player_set banned;
    const char (*ban_messages)[PURR_MESSAGE_BYTES];
    bool closed;                 // Takes no one new from the start, only players coming back
    const purr_jobs *jobs;       // Threads to run ticks on (purr/jobs.h), or NULL: this one
    // Where the match's store is kept (Storage.Save, Load, Delete and List in
    // match code): files under this provider's persistent root, in `Purr/store/`
    // (purr/storage.h). A tick's requests are carried out on the provider's own
    // thread where it has one (purr_io.post), after the tick, and else as the
    // tick ends; the server waits for them as it's destroyed. It outlives the
    // server. NULL: nothing is kept, so saves go nowhere and every load finds
    // nothing.
    const struct purr_io *io;
    // A host that keeps the match's store itself, in place of `io`'s files (a
    // managed match's service: purr/managed_run.h): each tick's requests go to
    // it as the tick ends, in order, and it answers loads and listings later
    // with purr_server_store_answer, which the server gives to ticks in the
    // order they were asked. It outlives the server. NULL: `io` keeps it.
    const struct purr_storage_host *store;
    // With `world`: what the match's start asked of the store where the host
    // ran the start itself, on the world it gives (a sharded world's root,
    // purr_shards; bound to it with storage_bind, purr/engine.h, as it ran), carried out
    // with the first tick's requests, before them. The server takes them,
    // leaving it empty. NULL: none.
    struct purr_storage *asked;
    // The host keeps a journal that must be on the disk before the store hears of a tick: what each tick asks of
    // the store waits beside the server until purr_server_store_release, which the host calls once the ticks'
    // records are kept. So the store never holds a save of a tick a recovery doesn't have.
    bool hold_store;
    // 64 bits nobody could guess, from the system, for the seed of the match
    // it starts (purr_game.seeded): no two matches go the same. NULL: the seed
    // is `seed`, and a run repeats exactly (tests and benchmarks). A match
    // that goes on from `world` keeps the seed it has.
    // Also seeds a private cookie-generation key, even for an unseeded game.
    // Network hosts should supply system entropy; NULL retains a process/time
    // fallback for test/benchmark hosts, without a secure-entropy guarantee.
    uint64_t (*entropy)(void);
    // With no entropy, the seed of the match it starts (Time.seed): its low 31
    // bits. 0 unless the host picked one.
    uint32_t seed;
    // Optional admission identity, supplied by a trusted host, outside ticks.
    // Asked of every hello of this build's, after the build is compared. A
    // nonzero 32-byte identity binds reconnects to that account; zero is
    // anonymous. Outside the simulated world and its hash. Migrating sessions
    // share match-scoped comparison tags, never the supplied identifier.
    void *identity_user;
    purr_identity_fn identity;
    // The match's journal: after each tick, a record of everything that went
    // into it (its players' inputs, joins and leaves, commands and shard
    // messages, their bytes whole), from which purr_replay makes the tick
    // again from the world before it. The bytes are the server's until the
    // call returns. NULL: none.
    void *journal_user;
    void (*journal)(void *user, uint32_t tick, const uint8_t *record, uint32_t size);
} purr_server_desc;

// Runs again, on `world` (the game's, at the record's tick), the tick a
// journal record says (purr_server_desc.journal): false, with the world in
// whatever state it reached, for bytes that aren't one, or when the world it
// makes isn't the one the server made (its hash).
bool purr_replay(const purr_game *game, void *world, const uint8_t *record, uint32_t size, const purr_jobs *jobs);
// The tick a journal record is of, or false for bytes that aren't one.
bool purr_replay_tick(const uint8_t *record, uint32_t size, uint32_t *tick);

typedef enum purr_replay_result {
    PURR_REPLAY_SAME,       // The tick ran again to the world the server made: its hash
    PURR_REPLAY_DIFFERENT,  // ...to another world: `got`, where the server's was `expected`
    PURR_REPLAY_UNREADABLE, // Bytes this build can't run (not a record, or another input, command or player count):
                            // the world is in whatever state reading them left it
} purr_replay_result;

// purr_replay, saying which of those it was, with the hash the record says the
// server's world had after the tick, and the hash of the world it made (0 when
// unreadable). A debugger's replay (purr/timeline.h) goes on after a world that
// differs, to show where it goes from there.
purr_replay_result purr_replay_check(const purr_game *game, void *world, const uint8_t *record, uint32_t size,
                                     const purr_jobs *jobs, uint64_t *expected, uint64_t *got);
// purr_replay_check, recording into `heard` (or NULL) what the tick sent that
// the game's local handlers hear, as the machine that ran the match heard it
// of its own tick (purr_game.tick_events): a debugger's local handlers hear a
// tick made again. The world comes out the same with or without it.
purr_replay_result purr_replay_heard(const purr_game *game, void *world, const uint8_t *record, uint32_t size,
                                     const purr_jobs *jobs, purr_event_log *heard, uint64_t *expected, uint64_t *got);

// Trusted room metadata and the complete concatenation of PurrLay's closed
// decisions. The supervisor must authenticate the metadata separately. The
// 32-byte SHA-256 digest covers only data[0..size), never the seed, seats or
// simulation ID (also 32 bytes). No player reports or checkpoints go here.
typedef struct purr_consensus_record {
    const uint8_t *simulation, *digest, *data;
    uint32_t size, players, seed, ticks;
    uint32_t rate; // The ticks a second the room closed: 0 for the game's (purr_game.tick_rate), or else 60
    bool legacy;  // v2, two players and 600 ticks. Otherwise v3 (or protocol 4 when compact).
    bool compact; // Protocol 4: unchanged inputs omitted (same_mask).
} purr_consensus_record;

// Maximum bytes per closed decision, or zero for an invalid recording size or room.
uint32_t purr_consensus_record_limit(uint32_t ticks, uint32_t players, uint32_t bytes, bool legacy, bool compact);

// Pull the same verification one applied tick at a time for private replay.
// The record and caller-owned, initially zero world must outlive the reader.
// next returns 1 for an endpoint (including its player masks), 0 only at a
// validated end, -1 on failure. Discard ALL output unless it reaches 0, or
// -1 with `changed` set: the room put another build in there, and what this
// one ran before it stands.
// Close a successful open even on early abandonment, then free the world.
typedef struct purr_consensus_playback {
    struct purr_client *client;
    purr_reader rows;
    uint32_t limit;
    uint64_t active, rejoined; // A bit a seat
    bool finished, changed;
} purr_consensus_playback;
bool purr_consensus_playback_open(purr_consensus_playback *play, const purr_game *game,
                                  const purr_consensus_record *record, void *world);
int purr_consensus_playback_next(purr_consensus_playback *play, uint64_t *hash);
void purr_consensus_playback_close(purr_consensus_playback *play);

// A match closed by hand, a tick at a time, in place of a relay: from nothing, or as a recording has it until somebody
// takes its players. Each tick is a decision as the relay writes one (protocol 4), which the playback above then runs, so
// what comes of it is a recording like any other: `row` after each tick, one after another, and `digest`.
// A seat follows the recording until it's taken, and one that's taken does as it's told. A seat that follows, past the
// recording's end, lets go of everything and stays. For private replays: one thread, and nothing of a network.
typedef struct purr_consensus_hand purr_consensus_hand;

// `record` may have no ticks (`ticks` 0): then nobody is in the match until they're taken. It and `world`, the caller's
// and zeroed, must outlive the hand. `let_go` writes the input (the game's input_size bytes) of a player who lets go of
// `held`, or who never held any (NULL). NULL for a game without inputs. Gives NULL for a record this game can't run.
purr_consensus_hand *purr_consensus_hand_open(const purr_game *game, const purr_consensus_record *record, void *world,
                                              void (*let_go)(void *input, const void *held));
// The three say false for a seat the match hasn't got, or for what makes no sense of it: `error` says why.
bool purr_consensus_hand_take(purr_consensus_hand *hand, uint32_t seat);  // Theirs to say from now on. In the match, if they weren't
bool purr_consensus_hand_give(purr_consensus_hand *hand, uint32_t seat);  // Back to what the recording has
bool purr_consensus_hand_leave(purr_consensus_hand *hand, uint32_t seat); // A taken one is gone from the match
// The input a taken seat holds, to change in place, then set: it's held until it's set again. NULL as above.
void *purr_consensus_hand_input(purr_consensus_hand *hand, uint32_t seat);
bool purr_consensus_hand_set(purr_consensus_hand *hand, uint32_t seat);
// One command of a taken seat, as the game packs it, in the next tick with room for it
bool purr_consensus_hand_command(purr_consensus_hand *hand, uint32_t seat, const uint8_t *data, uint32_t size);
// Runs the next tick: 1, 0 once the match has finished (nothing ran), -1 on failure, after which the hand is of no use.
int purr_consensus_hand_tick(purr_consensus_hand *hand, uint64_t *hash);
typedef struct purr_consensus_hand_state {
    uint32_t ticks;             // Run so far
    uint64_t active, taken;     // A bit a seat, as the last tick left them
    uint64_t rejoined;          // ...in the last tick
    bool finished, over;        // The match; and the recording, which has no more for those who follow it
    const uint8_t *row;         // The last tick's decision, until the next
    uint32_t row_size;
} purr_consensus_hand_state;
purr_consensus_hand_state purr_consensus_hand_said(const purr_consensus_hand *hand);
void purr_consensus_hand_digest(const purr_consensus_hand *hand, uint8_t digest[32]); // Of every row
const char *purr_consensus_hand_error(const purr_consensus_hand *hand);
void purr_consensus_hand_close(purr_consensus_hand *hand);

// Independently run the approved game from its seed, checking all decisions
// even after the simulation finishes. Supply a zeroed world of game->world_size
// bytes and space for ticks hashes. On success, *applied ticks ran (possibly
// zero), hashes[0..*applied) are their endpoint hashes, and the caller owns
// the resulting world (call game->free_world on it when supplied). On failure
// the world stays zeroed, *applied is zero and there is no result to use.
bool purr_consensus_verify(const purr_game *game, const purr_consensus_record *record,
                           void *world, uint64_t *hashes, uint32_t *applied);

// Whether a player's input of `game` goes on `network`: its most, packed (max_input_bytes), is no more than a
// datagram of the network has room for (purr_input_room of purr_transport_datagram, and never of less than
// PURR_NET_MTU_LEAST). Where it isn't, `why` (NUL-ended, cut at `size`, PURR_MESSAGE_BYTES holds it; NULL for no
// words) says the input's size, the datagram's, the room it has and the datagram that would carry the input, or
// that none would. purr_server_create and purr_client_create give NULL for a network it doesn't go on, and
// purr_session_open and purr_session_join refuse one, each saying the same on stderr: a match on it would go on
// with every player's input doing nothing.
bool purr_session_input_fits(const purr_game *game, const purr_transport *network, char *why, size_t size);

purr_server *purr_server_create(const purr_server_desc *desc, double now);
// Tells every player the match is over, and closes the transports.
void purr_server_destroy(purr_server *s);
// Reads what arrived, runs the ticks that are due, and sends each player what's new.
void purr_server_update(purr_server *s, double now);
const void *purr_server_world(const purr_server *s);
// The answer of the host that keeps the store (purr_server_desc.store) to the
// load or listing its requests numbered `number` (purr_storage_host): it goes
// to the first tick after it and every answer asked before it are in.
// purr_storage_answer says what's checked: false, and nothing changed, for one
// that answers nothing waiting, or isn't the request's answer. Between
// updates, on the thread that updates the server.
bool purr_server_store_answer(purr_server *s, uint64_t number, uint32_t outcome, const uint8_t *data, uint32_t size,
                              bool more);
// With purr_server_desc.hold_store: the ticks so far are kept, and what they asked of the store goes to it, in
// order. Before its first tick, what the match's start asked goes too.
void purr_server_store_release(purr_server *s);
// Returns once everything the store was handed is carried out and on the disk (purr_storage_settle): before a
// checkpoint is kept. False where it couldn't be written.
bool purr_server_store_settle(purr_server *s);
uint32_t purr_server_tick(const purr_server *s); // Ticks run so far
// Whether its match ended: it runs no more ticks. Its players may not have the last one yet (purr_server_over).
bool purr_server_ended(const purr_server *s);

// The clock of a world that several servers run parts of (purr/shards.h), for each of them alike: they run the same
// ticks, and what their machine was too slow for is kept or dropped for all of them or for none.
typedef struct purr_world_clock {
    double since;    // From here on a tick falls due every 1 / tick_rate seconds...
    int64_t due;     // ...this many of the server's own ticks (purr_server_tick) having been due by then
    uint32_t through; // It runs none past this many until it's told a later one
    uint32_t most;   // What it says to players it's behind by, at most: the rest is dropped
    bool more;       // Another update at the same time follows, which sends what both ran
} purr_world_clock;
// From now on the server's ticks are this clock's, not its own.
void purr_server_set_clock(purr_server *s, const purr_world_clock *clock);
// How many ticks have been due by `now` on a clock that started at `since`.
uint64_t purr_ticks_between(double since, double now, uint32_t tick_rate);
// Ticks a server runs in one update at most
#define PURR_TICKS_PER_UPDATE 8u
// What a server that's behind the time owes, by how many ticks it's behind after an update ran all it may
typedef struct purr_owed_ticks {
    double behind_since; // When an update first left some, below 0 when none is left
    bool swamped;        // It didn't get there in time: it owes nothing until an update leaves none
} purr_owed_ticks;
uint32_t purr_owed_most(uint32_t tick_rate); // How many it owes at most
// How many of them stay due: the clock drops the others. `others`: whether a player of another machine is in the match.
uint32_t purr_owed_keep(purr_owed_ticks *owed, uint32_t behind, bool others, uint32_t tick_rate, double now);
// Whether a player of another machine is in the match.
bool purr_server_others(const purr_server *s);
uint32_t purr_server_player_count(const purr_server *s);
// Whether its match ended (purr_game.ended) and every player has the last tick, or was given the time for it. Its host
// lets go of it then: let go of as soon as its world says it ended, it leaves players without what the match came to.
bool purr_server_over(const purr_server *s);
// Joins it refused because the joiner's build of the game is another, one a joiner however many times it asked
// (a host says so where its messages go: purr/embed.h's log, purr run's)
uint32_t purr_server_refused_builds(const purr_server *s);
// Host recovery metadata, separate from deterministic world bytes. Save together
// with the world at an update boundary; transport connections are never persisted.
typedef struct purr_server_recovery {
    purr_player_set players, leaving;
    // Caller-provided output arrays, each purr_game_players(game) entries.
    uint64_t *digests;
    uint8_t (*identities)[32];
    // The players banned from the match (purr_server_ban), and into
    // `ban_messages`, when it isn't NULL, their messages.
    purr_player_set banned;
    char (*ban_messages)[PURR_MESSAGE_BYTES];
    purr_player_set replaced; // Numbers given to somebody else, whose join hasn't run
    uint32_t tick_rate;
    uint32_t seed;
    float dt;
    bool closed, started;
} purr_server_recovery;
void purr_server_recovery_state(const purr_server *s, purr_server_recovery *out);
// Trusted host metadata; false (and zero output) for anonymous/unknown players.
bool purr_server_player_identity(const purr_server *s, purr_player_id player, uint8_t identity[32]);
// Sends `player` away: they go offline with PURR_DISCONNECT_KICKED and
// `message` (NULL for none), and PlayerLeft follows at the end of the next
// tick. A goodbye can be lost: one who didn't hear it is told again whenever
// they're in touch, still sending or joining again. It's a kick, not a ban:
// once they know, they can join again while the match takes players. False
// if they aren't in the match, or they're on its machine (local_first).
bool purr_server_kick(purr_server *s, purr_player_id player, const char *message);
// Kicks `player` if they're in the match (PURR_DISCONNECT_BANNED, with
// `message`), and refuses them for the rest of it the same way, open or
// closed. A ban is of the player as admission knows them: the slot their
// cookie's digest is, and with a trusted identity host
// (purr_server_desc.identity) the account that slot is bound to, which a new
// cookie doesn't get past. A machine that lost its cookie and has no such
// identity is someone new to the server. The slot stays theirs while the ban
// holds, so their PlayerID is given to nobody else, and the ban goes with the
// match when it changes hands or is recovered. False for a slot nobody has
// played in, or this machine's own player (local_first).
bool purr_server_ban(purr_server *s, purr_player_id player, const char *message);
// Lifts the ban: they can join again, as the same player, while the match
// takes players. False if they weren't banned.
bool purr_server_unban(purr_server *s, purr_player_id player);
bool purr_server_banned(const purr_server *s, purr_player_id player);
// What carries the server's transport `transport` (0 or 1: its second is the
// network's, purr_session_open) says its connection to the machine at
// `address` is gone, as a network that has connections can: the player there
// leaves the match now, as one that fell silent leaves it seconds later, and
// PlayerLeft follows at the end of the next tick. It's sent no goodbye, as
// nothing reaches it, and it can come back as the same player. False where no
// player's datagrams come from there.
bool purr_server_lost(purr_server *s, uint32_t transport, purr_address address);
// A shard message (purr/shard.h) for the match, from the orchestrator or
// another shard: the server applies it at the start of a coming tick, in the
// order they were handed it, and its players get it in that tick's frame and
// apply it the same way. The bytes are copied. False when the game isn't
// sharded, the message is bigger than PURR_SHARD_MESSAGE_LIMIT, or there's no
// memory for it.
bool purr_server_inject(purr_server *s, const uint8_t *data, uint32_t size);
// How many handed shard messages are still waiting for a tick: not the
// answers of the match's store (purr/storage.h) waiting with them.
uint32_t purr_server_injected(const purr_server *s);
// The `i`th message waiting, shard message or store answer, from the first to
// be applied: its bytes and size, NULL past the last.
const uint8_t *purr_server_injected_message(const purr_server *s, uint32_t i, uint32_t *size);
// Drops those of a kind (their first byte, purr_shard_kind) still
// waiting, and says how many: a reloaded sharded world drops its ghosts on
// their way, which are sent again whole.
uint32_t purr_server_drop_injected(purr_server *s, uint8_t kind);
// Shards: packets (purr_session_send_packet) are for the players of every shard, and each player's machine hears them
// from the shard it's at home on. On, the server keeps what its players send for the others until it's taken
// (purr_server_carried_packets: valid until the server's next update), and purr_server_hand_packets gives its players
// what another's sent: false, stopping there, for bytes that aren't any. The match's ticks have no part in it, and what
// doesn't come is lost, as packets are.
void purr_server_carry_packets(purr_server *s, bool on);
const uint8_t *purr_server_carried_packets(purr_server *s, uint32_t *size);
bool purr_server_hand_packets(purr_server *s, const uint8_t *data, uint32_t size);
// Shards: a player of the world, who joins this shard's match as `player` by
// presenting `cookie` (the one their first shard gave them), closed or not.
// False when another player has the slot.
bool purr_server_admit(purr_server *s, purr_player_id player, uint64_t cookie);
// Releases that reservation once the player left the world: they're away, as a player who left a match with one
// server is, and come back with their cookie as themselves until another is admitted to or given their slot.
// An existing connection or migration reservation is unchanged.
void purr_server_unadmit(purr_server *s, purr_player_id player);
// Whether a player is in the match on a connection now, and their cookie (0
// for none).
bool purr_server_connected(const purr_server *s, purr_player_id player);
uint64_t purr_server_cookie(const purr_server *s, purr_player_id player);

// ---------------------------------------------------------------------------
// Client

typedef struct purr_client purr_client;

// What developers change of a match that no host runs, in an editor: a room's (purr_session_join_consensus). An edit goes
// through the room as a command does, and every machine puts it in its world after the same tick with `apply`. An edit
// counts only while the machine of everyone in the room is an editor, so a build that players have meets none as it plays
typedef enum purr_room_edits_as {
    PURR_ROOM_EDITS_REFUSED, // One a room has from before this player came keeps them out: a release build
    PURR_ROOM_EDITS_TAKEN,   // ...is put in as it was, and this machine is no editor: a development build
    PURR_ROOM_EDITS_MADE,    // This machine is an editor, and may edit (purr_session_room_edit)
} purr_room_edits_as;

// Puts an edit in `world`, right after a tick. It has to come to the same on every machine, so what it does follows from
// the world and the edit's bytes alone, a refusal (false) too. What the match's handlers sent of it for local ones goes
// into `events`, where that's asked (not NULL). A joining player's machine calls it on another thread than the session's
typedef bool (*purr_room_edit_fn)(void *user, void *world, const uint8_t *data, uint32_t size, purr_event_log *events);

typedef struct purr_room_edits {
    purr_room_edits_as as;
    purr_room_edit_fn apply;
    void *user;
} purr_room_edits;

typedef struct purr_client_desc {
    const purr_game *game;
    purr_transport transport;
    purr_address server;
    purr_sample_fn sample; // NULL for a game without an input
    void *user;
    // The ticks a second a room this client opens (purr_session_join_consensus) was asked for: 0 for the game's
    // (purr_game.tick_rate), or else 60. One it joins says its own, which this client then runs at.
    uint32_t tick_rate;
    uint32_t timeout; // Seconds of the server's silence before it gives up; 0 for the game's (purr_game.timeout), or else 5
    int32_t late_join; // How it joins a Consensus match under way; 0 for the game's (purr_game.late_join)
    // Ticks its inputs wait at the server at the least, before their tick
    // runs: 0 on the server's machine, 1 or more over a network. The server
    // says how long they waited, and the client keeps the least of that at
    // this, so they're as early as the network's unevenness needs and no
    // earlier: all of that wait is time later that the others see this player,
    // and time further that it runs ahead of them.
    uint32_t lead;
    // ...or only as early as has all but about one in a hundred there in time,
    // by how long they've waited of late: what a player over a network wants.
    // `lead` is then what it starts with.
    bool lead_frame;
    uint64_t cookie;       // From an earlier connection to this server, to be the same player again; 0 for none
    bool knew_kick;        // ...which kicked it, as it heard: the server lets it in again (see purr_server_kick)
    const purr_jobs *jobs; // Threads to run ticks on (purr/jobs.h), or NULL: this one
    // A world like the match's, such as the last one it had of a match that
    // changed hands (the game's purr_world, copied): the server only sends what
    // it lacks. NULL: the whole world comes. It's a world this machine had, so
    // its entities aren't new to it: with `events`, only the entities the
    // match's world makes newly available are heard as Shown when it comes.
    const void *base;
    // The real time, in nanoseconds, to measure what the game's ticks cost:
    // a client predicting (PURR_PREDICTION_ROLLBACK) keeps running them again
    // within `resim_budget` seconds a frame by delaying its input. NULL: no
    // clock, so no delay but what the game's prediction setting asks, and a
    // run is the same however fast the machine (benchmarks and tests).
    uint64_t (*now_ns)(void);
    // Seconds a frame may spend running predicted ticks again; 0 for 0.004. Below 0 it's that too, but those that run again
    // for their age alone are always spread over several, clock or not
    double resim_budget;
    // How long it guesses that another player's input stays as it was, past
    // the last tick the server confirmed: 0 for 0.15 seconds. Further ahead
    // than that, it predicts with the others having let go
    // (purr_game.let_go_inputs), so a guess that was wrong moves things by
    // what a player does in that long at most, however far ahead a slow
    // connection has it run. To the nearest tick; a second or more is as far
    // as a client predicts anyway, so then nothing is let go.
    double guess_seconds;
    purr_view_correct_fn correct_views; // Optional: coalesced replay corrections, using `user`
    // Where what the match sends goes for this machine's local handlers
    // (purr/events.h), once its host takes it from there (`taken`): each event
    // once, however often its tick ran again, and again, as verified, once the
    // server confirmed the tick. The host hands it to the game's local state
    // before each frame (purr_local_events). NULL: nobody listens. The
    // entities a world it's sent has that this machine didn't have are heard
    // as Shown when the world comes (purr_game.hear_arrived): all of its
    // first world's, but for `base`'s, and of one sent again, those its own
    // world at that tick lacked, and for the handlers that hear confirmed
    // ticks, those its last confirmed world lacked.
    purr_event_log *events;
    const purr_room_edits *edits; // Of a room's match, by a developer: NULL as for none. It outlives the client
} purr_client_desc;

typedef struct purr_client_status {
    purr_session_state state;
    // How far it is on its way into the match, 0 to 1, for a loading bar: the world as it comes, and in a Consensus room
    // the ticks before this player came as they're run. It never goes back while one join lasts. 1 once connected
    float join_progress;
    purr_disconnect_reason reason; // Once it's offline again
    purr_player_id player;         // This machine's player, once connected
    // The network's round trip to the server: from when this machine sent to
    // when the answer arrived, less what the server held it. No wait for an
    // update is in it, on either machine (purr_transport.clock)...
    uint32_t ping_ms;
    // ...and what an answer takes to be read, those waits in it: from the
    // update that sent to the update that reads it. What the client waits by.
    uint32_t answer_ms;
    uint32_t verified_tick;        // Ticks the server has confirmed
    uint32_t predicted_tick;       // Ticks run, predicted ones included
    uint32_t server_tick;          // The server's tick as it last said: the ticks before it are the ones it has run
    uint32_t delay_ticks;          // Ticks this machine's input is delayed by (purr_prediction)
    // What the delay goes by, in milliseconds: what running its predicted
    // ticks again would cost now, were a guess wrong, the most one such
    // rollback may take a frame, and what rollbacks have cost an update of
    // late, on the whole. 0 where it doesn't predict, or has no clock.
    float rollback_ms;
    float rollback_most_ms;
    float resim_ms;
    uint32_t rollback_pace; // Ticks it leaves between rollbacks, whatever they're for: 1, or 2 or 3 where one costs much of the budget
    float early_ms;                // How long this machine's inputs waited at the server before their ticks ran, as it last said: under 0, too late
    uint32_t late_ticks;           // Ticks the server ran without an input this machine sampled for them, which came too late, so far
    // In a Consensus room: most of this machine's inputs of the last seconds came too late, so the match goes on
    // without them. The round trip to the relay is longer than inputs can go ahead for, or carries them too unevenly.
    bool inputs_late;
    uint32_t again_ticks;          // Predicted ticks it ran again so far, after one went otherwise than it guessed
    uint32_t run_ticks;            // Ticks it ran so far, all of them: as the server sent them, predicted, and again
    uint32_t ahead_ticks;          // ...and the predicted ones among them, again_ticks included
    // The times the server sent it the world again, after the first, by why. `resyncs`: this machine has the whole
    // world, a tick the server confirmed came out otherwise on it (its hash wasn't the server's, or what the
    // server sent of the tick couldn't be put on its world), and the world it asked for came. That is a fault
    // somewhere: a game's code that isn't deterministic, a world written from outside the simulation. A match
    // that runs right has 0. `world_resends`: every other time, with nothing found wrong with its world: it fell
    // further behind than the server keeps ticks for (four seconds: a machine that stopped that long, a network
    // that carried nothing), or the server's world was not to be reached tick by tick (a build that changed under
    // the match, a scene's preparation). In a game whose players each see part of the world (client projections)
    // every world sent again is a `world_resends`: a tick that comes out otherwise there is what something hidden
    // from the player looks like, a repair puts it right, and the world comes only where a repair couldn't be
    // used, so such a game's `resyncs` stay 0 and say nothing of its code.
    uint32_t resyncs;
    uint32_t world_resends;
    // Repairs taken, in a game with client projections: what this player may know of a tick, sent in the world's
    // place after a tick came out otherwise here, or by the server in a frame's place. No count of faults.
    uint32_t repairs;
    uint32_t near_kept;            // Confirmed ticks run whole that kept later predictions (far rows or shard messages)
    uint64_t world_bytes;          // Bytes the server sent of worlds so far: whole, as deltas, and the hashes of their pages
    uint64_t cookie;               // What makes this player this player again, on the next connection
    char message[PURR_MESSAGE_BYTES]; // Why it left, in words to show the player: a kick's or a ban's, what differs in a wrong build
} purr_client_status;

// What views draw: the latest tick's world, the one before it, and how far
// this moment is between them (0 to 1), to blend them. Views draw a tick late
// that way, but smoothly at any tick rate. `previous` is NULL right after the
// world arrives. `verified` and `verified_previous` bracket a separate confirmed
// presentation clock, which holds at the latest confirmation without extrapolating.
// `verified_alpha` blends that interval. An entity
// in neither it nor `current` is gone for good, where one only `current` lost
// may be back once the server says how the tick went, so what this machine
// keeps for the match's entities (their local fields) goes by both.
typedef struct purr_view_worlds {
    const void *current; // NULL outside a match
    const void *previous;
    float alpha;
    const void *verified; // NULL outside a match
    const void *verified_previous;
    float verified_alpha;
    uint32_t verified_tick; // Upper endpoint of the confirmed presentation interval.
} purr_view_worlds;

purr_client *purr_client_create(const purr_client_desc *desc, double now);
// Tells the server it's leaving, and closes the transport.
void purr_client_destroy(purr_client *c);
// Seconds of the server's silence before it gives up (purr_client_desc.timeout), from now on
void purr_client_set_timeout(purr_client *c, uint32_t seconds);
void purr_client_update(purr_client *c, double now);
// Copies a command to resend until its sequence is in a verified world (or,
// unordered, its id was applied). Its channel is its type's, which the bytes
// say (purr_game.check_command). False outside a connected match, for invalid
// bytes, a full queue (PURR_COMMAND_PENDING in its channel), or when its
// 32-bit sequence is exhausted. After a layout change a remote client waits
// for a fresh authoritative world. Commands never predict by repeating. One
// bigger than PURR_COMMAND_BYTES goes in chunks (see PURR_COMMAND_LIMIT).
bool purr_client_send_command(purr_client *c, const uint8_t *data, uint32_t size);
purr_client_status purr_client_status_of(const purr_client *c);
// How many events handlers that wait for confirmation missed since this was last asked: this machine fell so far behind
// that it was sent the world again, and more happened meanwhile than goes with a world (the oldest are left out).
uint32_t purr_client_missed_events(purr_client *c);
// Adds the bytes it sent and received over networks so far, as purr_session_status counts them.
void purr_client_add_traffic(const purr_client *c, uint64_t *sent, uint64_t *received);
// What views read: the world as predicted, up to predicted_tick. NULL until connected.
const void *purr_client_world(const purr_client *c);
// The world up to verified_tick, which the server confirmed. NULL until connected.
const void *purr_client_verified_world(const purr_client *c);

// A client's world that came out otherwise than the server's, kept to compare: on, a client that
// has the whole world keeps its own world of the tick whose hash wasn't the server's, and when the server's world
// comes (a resync), runs its own on to that world's tick with the frames it has and hands both over, once, by
// purr_client_difference_of. Off by default: on, a resync costs a world copy and the ticks between, which is how a
// developer finds the fields where two machines differ.
void purr_client_keep_differences(purr_client *c, bool on);
typedef struct purr_client_difference {
    uint32_t tick;     // The tick whose world first differed
    uint32_t compared; // The tick both worlds below are of
    const void *mine;  // This machine's, run on from `tick` (NULL where the frames to run it on weren't there)
    const void *theirs; // The server's, as it sent it
} purr_client_difference;
// A difference found since the last call: true once for each, its worlds the client's until its next update.
bool purr_client_difference_of(purr_client *c, purr_client_difference *out);
// What views draw, as of the client's last update.
purr_view_worlds purr_client_view(const purr_client *c);
// After drawing purr_client_view, record its timestamp. This alone copies no
// worlds: old endpoints are kept only if a later replay replaces them.
void purr_client_mark_presented(purr_client *c);
// How long half of what a correction moved takes to ease out of what views draw, in seconds, as things are now. The
// rest goes at the speed it has by then, so all of it is gone in 2.44 of these.
// Another player that changes its velocity by dv is guessed wrong by dv times how far
// ahead of the server this machine runs. Eased out with that same time as its time constant, what is drawn goes at most
// dv faster than the match has it, whatever the speeds and the network are: shorter is a jolt, longer lags for nothing.
// 0.075 at the most, and before a match.
float purr_client_ease_seconds(const purr_client *c);
// A sharded match's client of a shard beside the one its machine plays in
// (purr/shard_client.h): what it corrects says so (purr_view_correction.beside).
void purr_client_set_beside(purr_client *c, bool beside);
// Update the shards this machine follows together so each can borrow the others' predicted worlds.
void purr_clients_update(purr_client *const *clients, uint32_t count, double now);
// The clients of a sharded match's shards that one machine follows, by shard (NULL for one it doesn't), once they were
// updated: what one's world as predicted sent into another's shard is in that one's as predicted from then on, as its
// server will have it (engine/src/session_arriving.h).
void purr_clients_hand_over(purr_client *const *clients, uint32_t count);

// ---------------------------------------------------------------------------
// Session: what a host program uses. Start runs a server with this machine's
// player on it, which Open lets other machines join; Join is a client of
// another machine's server.

typedef struct purr_session purr_session;

// Packets: what one player's machine tells others' outside the match (a voice chat's sound, a cursor), each of a type
// the game or an add-on of it numbers (a hash of what the type is). They may be lost, come twice or in another order, and
// no world, command, snapshot or recording has them. A machine is sent only the types it hears, in a hosted match and in
// a Consensus room alike.
#define PURR_PACKET_BYTES 512u // The longest
#define PURR_PACKET_TYPES 32u  // The most a machine hears
// `data` lasts for the call, on the thread of the session's update. It must not change or destroy its session.
typedef void (*purr_packet_fn)(void *user, purr_player_id sender, uint32_t type, const uint8_t *data, uint32_t size);

typedef enum purr_packet_result {
    PURR_PACKET_SENT,      // On its way, as far as this machine knows: also one for nobody
    PURR_PACKET_NO_MATCH,  // This machine is in no match, still joins one, or only watches it
    PURR_PACKET_TOO_BIG,   // Over PURR_PACKET_BYTES
    PURR_PACKET_TOO_OFTEN, // Over 60 a second of this type, past a burst of 15
    PURR_PACKET_TOO_MANY,  // Over 240 a second of all types, past a burst of 60
    PURR_PACKET_NO_RELAY,  // The room's relay is from before packets
} purr_packet_result;

typedef struct purr_session_desc {
    const purr_game *game;
    uint32_t tick_rate; // The matches it starts: 0 for the game's at the time (purr_game.tick_rate), or else 60
    uint32_t timeout;   // Seconds it waits for a silent machine: 0 for the game's (purr_game.timeout), or else 5
    int32_t late_join;  // How it joins a Consensus match under way: 0 for the game's (purr_game.late_join)
    purr_sample_fn sample;
    void *user;
    const purr_jobs *jobs;    // Threads to run ticks on (purr/jobs.h), or NULL: this one
    const struct purr_io *io; // Where the matches it hosts keep their store (purr_server_desc.io), or NULL: nowhere
    uint64_t (*now_ns)(void); // The real time, for its clients to keep within their budget (purr_client_desc), or NULL
    double resim_budget;      // Seconds a frame a client may spend running predicted ticks again; 0 for 0.004
    double guess_seconds;     // How long its clients guess that others' inputs stay as they were; 0 for 0.15 (purr_client_desc)
    uint64_t (*entropy)(void); // For match seeds and private cookie keys (purr_server_desc); NULL: test/benchmark fallback
    uint32_t seed;             // With no entropy, the seed of every match it starts: 0 unless the host picked one
    purr_view_correct_fn correct_views; // Optional: presentation corrections, using `user`
    purr_room_edits edits; // How it takes what developers change of a room's match. Zeros: as a release build does
    // Who the players on other machines are, in the matches it hosts (purr_server_desc.identity); NULL: anyone.
    // This machine's own player isn't asked about.
    void *identity_user;
    purr_identity_fn identity;
    // Goes around each network a match is opened on, joined over or taken over on, as the session is given it (a
    // gate's, purr/gate.h): what it answers is used in its place. A joiner's has the server's address; NULL: none.
    void *around_user;
    purr_transport (*around)(void *user, purr_transport network, bool hosts, purr_address server);
    // A sharded game's matches on this machine (purr/shards.h): the box the
    // regions divide, regions along each axis to start with (0 counts as 1),
    // and how many entities a region's shard owns before it splits (0: never).
    purr_shard_box shard_world;
    uint32_t shard_split[3];
    uint32_t shard_most;
    // The match this machine runs has its ticks beside the frame: an update begins the tick that's due and
    // hands it to `jobs`' leading thread (purr_jobs.lead), and returns; the tick's systems, changes, handlers
    // and hash run there while the host goes on to its views and its drawing, and an update after ends it:
    // this machine's player gets its world, the other players its frame, and local handlers what it sent. So a
    // frame with a tick costs the host's thread the longer of the two, not their sum. For that, views show the
    // moment of the update they were last taken after (purr_session_view): one frame behind, as every tick
    // due by then has ended by the time they're taken again, so nothing waits where the tick fits in a frame.
    // Input isn't later for it: a tick still takes what was sampled at the update that begins it. What the
    // match's code and the views share outside the worlds (a game's C) is used from two threads at once.
    // Nothing without a leading thread, in a sharded match, or in a match another machine runs.
    // purr_session_set_alongside changes it between updates.
    bool alongside;
} purr_session_desc;

typedef enum purr_session_event_kind {
    PURR_SESSION_CONNECTED_EVENT,
    PURR_SESSION_DISCONNECTED_EVENT,
    // The match this machine was in ended for another it starts or joins (purr_session_leave_for_another): what local
    // code kept for it goes (purr_local_match_over), and nothing says Disconnected, as nothing went wrong and nobody
    // asked to leave. The status' disconnects doesn't count it. A join that then fails says Disconnected for that.
    PURR_SESSION_REPLACED_EVENT,
} purr_session_event_kind;

typedef struct purr_session_event {
    purr_session_event_kind kind;
    purr_disconnect_reason reason;    // Disconnected
    char message[PURR_MESSAGE_BYTES]; // ...and a kick's message
} purr_session_event;

typedef struct purr_session_status {
    // Its client's. In no match, `reason` and `message` are what its last match ended with, as its Disconnected
    // event said them (a kick's or a ban's message; the words of a network that failed, purr_session_fail_message),
    // until it is in a match again: the event is taken once, and this is what is read after it.
    purr_client_status client;
    // Matches it has left, been sent out of or failed to join, counted as each one's Disconnected is said (wrapping):
    // what looks at the status once a frame hears each of them once, by `client.reason` and `client.message`. One it
    // left for another it starts or joins isn't one of them (PURR_SESSION_REPLACED_EVENT)
    uint32_t disconnects;
    bool server; // This machine runs the server
    bool open;   // ...and other machines can join it (purr_session_open)
    // Seconds the match this machine runs skipped: updates further apart than
    // the ticks its server runs in one, where the rest never happens.
    double skipped;
    // Bytes this machine sent and received over networks since the session was
    // made, in its datagrams (what lower layers add isn't counted). Its own
    // match, over loopback, isn't a network.
    uint64_t sent_bytes;
    uint64_t received_bytes;
} purr_session_status;

purr_session *purr_session_create(const purr_session_desc *desc);
void purr_session_destroy(purr_session *s);
// A match on this machine, which runs its server; closed until it's opened.
// Leaves the one it's in first.
void purr_session_start(purr_session *s, const void *start, double now);
// Whether the matches this machine starts from now on have a player of its own: they do, unless this says no. Without
// one it runs the server and shows the match: its status is connected with no player ({0}), it takes nobody's place
// among the match's players, and it samples no input and sends no command. The match's first tick waits for the first
// player who joins it, as a dedicated server's does. A sharded game's needs a player here, and fails saying so.
void purr_session_play(purr_session *s, bool plays);
// Whether this machine is in such a match now: it runs the server, and nobody plays on it
bool purr_session_watches(const purr_session *s);
// A command for the match this machine runs, with no player for its sender: one of the game's [HostOnly] alone
// (purr_game.host_command), of PURR_COMMAND_BYTES at most. It's in the match's next tick, or its first where that waits
// for a player. False: this machine runs no match, or it's no such command
bool purr_session_send_host_command(purr_session *s, const uint8_t *data, uint32_t size);
// This machine's player joins that match, which goes on: they're a player from then on, as one who came over the network
// is, and the session connects again (PURR_SESSION_REPLACED_EVENT, then PURR_SESSION_CONNECTED_EVENT). Where their account
// is known (purr_session_bind_host), they have the place in the match it had. PURR_DISCONNECT_LEFT as they do, else why
// they can't, the match as it was: _FULL, _BANNED with the ban's `message`, or _FAILED where this machine watches none
purr_disconnect_reason purr_session_play_here(purr_session *s, const char **message);
// The same, going on from `world` (the game's purr_world), for hot reloading
// where a new build is a new program, as on the web. `players` are in it
// already: this machine's player is the first of them, with no PlayerJoined.
void purr_session_start_from(purr_session *s, const void *world, purr_player_set players, double now);
// A match that goes on in another program on this machine, as a page's new build is one: what the next program's
// session needs beside the world to have the same players. Of the match this machine runs: who is in it, which machine
// each is and who is banned; of one it joined: which of its players this machine is. The bytes it takes, written where
// `capacity` holds them. 0 in no match, and in a sharded one.
uint32_t purr_session_carry(const purr_session *s, uint8_t *out, uint32_t capacity);
// ...and in the new program, before its match: the next purr_session_start_from (its `players` are these) or
// purr_session_join is that match again. The others come back to it as the players they were, over the same network,
// as they do to a match that changed hands; one who doesn't leaves as any who goes quiet. False where the bytes aren't
// that, for this game.
bool purr_session_carried(purr_session *s, const uint8_t *bytes, uint32_t size);
// Whether that is a match it had joined: the next call is purr_session_join
bool purr_session_carried_joins(const purr_session *s);
// Lets other machines join the match this machine runs, through `network`
// (the session closes it as the match ends). A match opened before opens
// again on the network it had, so pass a zeroed transport first: false if it
// had none, and also if this machine runs no match (closing `network`). False
// too, `network` closed and the match as it was, where the game's input can't
// go on `network` (purr_session_input_fits), which stderr says.
bool purr_session_open(purr_session *s, purr_transport network);
// The match this machine runs can't be opened as it was asked to be, which only its network could tell, as where another
// match has its code: that network goes, the match goes on closed to others, and whoever came by it meanwhile is sent
// out with `message`. The next purr_session_open takes another network.
void purr_session_unopen(purr_session *s, const char *message);
// Associates the local player with the account verified by the game's authenticator: before opening, or before they join
// the match this machine runs with nobody on it (purr_session_play_here).
bool purr_session_bind_host(purr_session *s, const void *account, uint32_t size);
// That opening or that join was denied: reports the reason without tearing down the local match.
void purr_session_open_denied(purr_session *s, purr_disconnect_reason reason, const char *why);
// No one else joins the match from now on; the players in it stay.
void purr_session_close(purr_session *s);
// Sends a player on another machine out of the match this machine runs (see
// purr_server_kick). False, doing nothing, on a client, for this machine's own player and for one who isn't there.
bool purr_session_kick(purr_session *s, purr_player_id player, const char *message);
// The same for every player on another machine.
void purr_session_kick_all(purr_session *s, const char *message);
// Bans a player of the match this machine runs (see purr_server_ban), or
// lifts that. False, doing nothing, on a client, for this machine's own player, for one who never played there, and
// for one who isn't banned.
bool purr_session_ban(purr_session *s, purr_player_id player, const char *message);
bool purr_session_unban(purr_session *s, purr_player_id player);
// The network the match this machine runs is open on (purr_session_open) lost
// its connection to the machine at `address` (see purr_server_lost). False on
// a client, or where no player is there.
bool purr_session_lost(purr_session *s, purr_address address);
// What the host's network calls this machine's own player, in a match this
// machine runs: said to the match as that player joins, and again whenever
// another is given while it is in one (purr_game.player_numbered). 0, as it
// starts: nothing. A player on another machine is numbered by the transport
// it joined on (purr_transport.number).
void purr_session_number(purr_session *s, uint32_t number);
// The player whose datagrams come from `address` to the match this machine
// runs, on the network it is open on: no player (a zeroed ID) where nobody's
// do, and on a client. `ready`, where it isn't NULL: whether that player has
// written back and is being sent no world, which is what the server knows of
// a player that has the match's world. It reads what only the caller's thread
// writes, and waits for no tick that runs beside the frame.
purr_player_id purr_session_player_at(const purr_session *s, purr_address address, bool *ready);
// Joining the server it joined last, it's the same player again, if the server
// still has room for them. While migrating, it's the match's next server.
// Where the game's input can't go on `network` (purr_session_input_fits) the
// join ends at once, `network` closed: Disconnected, PURR_DISCONNECT_FAILED,
// with the words as its message.
void purr_session_join(purr_session *s, purr_transport network, purr_address server, double now);
// What the messages of the next join call its server (the address as the player gave it: "127.0.0.1:7777", where a
// network's own numbers name nothing to a person): a timeout's "Nothing answered at ...", a refusal's "It was the
// host at ...". With none, an IPv4 address or a room's code says it, and other servers go unnamed.
#define PURR_SERVER_NAME_BYTES 64u
void purr_session_name_server(purr_session *s, const char *name);
// The ticks a second of the matches it starts, and of the rooms it opens, from the next one on (0: the game's). A
// match that runs keeps its own, and one joined runs at its host's or its room's.
void purr_session_set_tick_rate(purr_session *s, uint32_t tick_rate);
// Seconds this machine waits for a silent one (0: the game's), from now on, in a match that runs too.
void purr_session_set_timeout(purr_session *s, uint32_t seconds);
// ...and what that comes to in the match it is in: 0 on a network that says itself when a connection is lost
// (purr_transport.says_lost), where silence drops nobody.
uint32_t purr_session_timeout(const purr_session *s);
// How this machine joins a Consensus match under way (0: the game's), from its next join on...
void purr_session_set_late_join(purr_session *s, int32_t late_join);
// ...and what that comes to: seconds, or PURR_LATE_JOIN_ALWAYS or _NEVER. The room's adapter tells the relay.
int32_t purr_session_late_join(const purr_session *s);
// A match in a consensus room on `network` (PurrLay's relay): the supplied adapter owns admission and provides
// ordered decisions. This entry point bypasses the server datagram handshake. A player who comes late starts from
// another player's world: one the relay keeps a copy of, of up to PURR_CONSENSUS_SNAPSHOT_BYTES, or one it passes on
// as it's given, of up to PURR_CONSENSUS_WORLD_BYTES. Joining the room again after its connection was lost (a
// Disconnected other than PURR_DISCONNECT_LEFT and _ENDED), this session's player starts from the world it had.
// `opened` is for the machine that opened the room, NULL on any other (or see PURR_CONSENSUS_ENTERED): a purr_start,
// whose opening the match has on every machine. The adapter has sent its commands already, right behind its hello, each
// a command (0x11, numbered from 1) of two bytes 0xff and then its own.
#define PURR_CONSENSUS_SNAPSHOT_BYTES (8u * 1024u * 1024u)
#define PURR_CONSENSUS_WORLD_BYTES (64u * 1024u * 1024u)
// Before the welcome an adapter may give the session a message of its own, no relay's: this byte and a uint32_t, the
// milliseconds the relay took to answer its hello. The player's inputs then go far enough ahead for that round trip from
// the first tick on, rather than once enough of them came too late.
#define PURR_CONSENSUS_TRIP 0x8eu
// ...and this byte alone, in a room that whoever comes first opens: another player was there before this one. What
// `opened` has wasn't sent then, and the first tick says what the match opens with.
#define PURR_CONSENSUS_ENTERED 0x8fu
// At any time after the welcome, from an adapter whose inputs don't wait behind the rest of what it sends: this byte and
// a uint32_t, how many bytes of the rest it hasn't got rid of yet. A copy of the world leaves no faster than they go.
#define PURR_CONSENSUS_WAITING 0x96u
void purr_session_join_consensus(purr_session *s, purr_transport network, purr_address relay, const void *opened, double now);
// ...where the adapter knows nothing of the opening: called right after the join, this session sends those commands itself,
// behind the simulation's ID, which is the adapter's word to say its hello.
void purr_session_send_opening(purr_session *s);
// Why a game's matches can't be those at `tick_rate` ticks a second (0 for the game's), in a sentence that says what to
// change, or NULL for one whose can. The session's own rate (purr_session_desc) is what a room it opens was asked for.
const char *purr_session_consensus_refusal(const purr_game *game, uint32_t tick_rate);
// Ends the match this machine runs, for everyone: every player goes offline
// with PURR_DISCONNECT_ENDED, this machine's too, and no other machine takes
// it over: the server's transports hear it ended (purr_transport.end), which
// a room tells its relay, for players who missed the goodbye. Nothing on a
// client.
void purr_session_end(purr_session *s);

// Host migration (purr_game.host_migration), on the machine that runs the
// match: the room its players can meet in again when it goes, by its code and
// key ("" for none), which the server tells them. Once a frame will do.
void purr_session_set_room(purr_session *s, const char *code, const char *key);
// Whether this machine's match lost its server and waits to change hands: the
// room's `code` and `key` are where to meet. Until this machine takes it over
// (purr_session_take_over) or joins the one that did (purr_session_join),
// local code sees it connecting and views see the last world it had. Hosts
// fail it (purr_session_fail) if the room can't be reached.
bool purr_session_migrating(const purr_session *s, char code[PURR_ROOM_CODE_LENGTH + 1],
                            char key[PURR_ROOM_KEY_LENGTH + 1]);
// ...and until it's back in it, joined to the machine that took it over: its status says it's connecting, as a join's does
bool purr_session_changing_hands(const purr_session *s);
// This machine takes the match over: it runs the server from the last tick it
// verified, at the match's tick rate, taking players on `network` (the room).
// The others join it again as the same players; the last server's player
// leaves. Local code sees no Connected or Disconnected, only that this
// machine runs the server now.
void purr_session_take_over(purr_session *s, purr_transport network, double now);
// What carries this machine's connection to the match it joined says the
// connection to the host is gone, as a network that has connections can.
// Where the match can change hands (its host said where to meet, and this
// machine has the world), it waits to from now, as it would once the host's
// silence had lasted: purr_session_migrating is true, and so is this. False
// where it can't, or the session isn't a client in another machine's match:
// nothing changed, and the caller ends the match as it would have
// (purr_session_fail).
bool purr_session_host_lost(purr_session *s);
// The room this machine met its match in is gone: the relay closed it, or
// sent this machine away. Where the match can change hands, it waits to
// (purr_session_host_lost) and this returns at once; so does a match on its way to
// its next host, whose room went before this machine reached it, for 40 seconds
// after the first one went. Otherwise a client that was in the match hears
// Disconnected with _SERVER_LEFT, and one that hosted or was still joining with
// _FAILED and `why` ("" for a sentence of the session's own), each with a
// sentence.
void purr_session_room_lost(purr_session *s, const char *why);
// Whether this machine has all of its Consensus room's match, which is over there. A slow one can have seconds of it left to
// run, and then it doesn't matter that the room's link went.
bool purr_session_room_over(const purr_session *s);
// Leaves the match this machine is in, if any: the game hears Disconnected with PURR_DISCONNECT_LEFT. A player in a
// consensus room tells the relay so, as purr_session_destroy and a purr_session_fail with _LEFT also do: a room this
// leaves empty, with nobody's connection lost, closes at once and its name can be used again, where one a lost
// connection emptied waits two minutes for its players.
void purr_session_leave(purr_session *s);
// Ends the match this machine is in, if any, for another it starts or joins at once: local code hears
// PURR_SESSION_REPLACED_EVENT and no Disconnected (starting and joining do it themselves).
void purr_session_leave_for_another(purr_session *s);
// The system took this machine's player away, who didn't choose to go (a phone put the app in the background):
// the consensus room this session is in isn't told when it's left next, and waits as for a lost connection.
void purr_session_away(purr_session *s);
// A session that couldn't start, or whose network gave out: leaves the match,
// if it's in one, and reports Disconnected with the reason.
void purr_session_fail(purr_session *s, purr_disconnect_reason reason);
// The same, with bounded user-facing context in Disconnected.message.
void purr_session_fail_message(purr_session *s, purr_disconnect_reason reason, const char *message);
// Once per frame, with the host's time in seconds. When this machine runs the
// server, a long gap since the last update is a pause (a breakpoint, a
// browser that froze the page): the match goes on from where it stopped.
void purr_session_update(purr_session *s, double now);
// The first half of an update, for a host that sends what the session wrote itself, after its updates: what came, and this
// machine's inputs. True where those were written, and have to go out now: the ticks that purr_session_update runs next, for
// the same `now`, take long. Every other update is done whole, as purr_session_inputs_first is false.
bool purr_session_update_first(purr_session *s, double now);
bool purr_session_inputs_first(const purr_session *s);
bool purr_session_send_command(purr_session *s, const uint8_t *data, uint32_t size);
// The types of packets this machine hears from now on, in this match and those after it, and who is told of each: none
// with a `count` of 0. False past PURR_PACKET_TYPES, and then nothing changes. With none, nothing is sent or kept for it.
bool purr_session_hear_packets(purr_session *s, const uint32_t *types, uint32_t count, purr_packet_fn receive, void *user);
// To the `count` players of `to` who hear the type, or to every other player with `to` NULL. No players is nobody, and
// neither this machine's own nor one who isn't in the match is sent it. This machine needn't hear the type itself.
purr_packet_result purr_session_send_packet(purr_session *s, uint32_t type, const purr_player_id *to, uint32_t count,
                                            const uint8_t *data, uint32_t size);
// How many this machine sent lately, of each type and of all. A program whose frames run on another thread asks of a copy
// whether one may go, while the session is that thread's, and hands it to the session after: the session never has less
// left than the copy had.
typedef struct purr_packet_credit {
    double left, at;
    bool begun;
} purr_packet_credit;
typedef struct purr_packet_counts {
    struct {
        uint32_t type;
        purr_packet_credit credit;
    } sent[PURR_PACKET_TYPES];
    uint32_t sent_count;
    purr_packet_credit all;
} purr_packet_counts;
void purr_session_packet_counts(const purr_session *s, purr_packet_counts *out);
// Counts one of `type` that takes `size` bytes at `now`, a time of the session's: PURR_PACKET_SENT where it may go
purr_packet_result purr_packet_count(purr_packet_counts *counts, uint32_t type, uint32_t size, double now);
// Another number each time this session starts, joins or takes over a match, though its players and cookies be the same
uint64_t purr_session_generation(const purr_session *s);
// purr_client_missed_events of its player, over every region it follows in a world split between servers
uint32_t purr_session_missed_events(purr_session *s);
// The game it runs, or would: of the build that came in last (purr_session_set_game, purr_session_migrate)
const purr_game *purr_session_game(const purr_session *s);
// What the development tools of the machines in a match say to each other over its own connections (the host's edits:
// purr/embed.h's purr_embed_edits_next): messages between the server and each machine that joined it, whole, once and in
// order. A client has its server alone, so what it hears is the host's. In a match with no host every machine with a tool
// has every other, through the room (a relay that passes nothing on has nobody). Off until it's turned on, and then nothing is
// sent or read; it stays on across matches. On, a connection that has nothing to say sends nothing.
#define PURR_SHARE_BYTES (12u << 20)  // The longest message to a machine that joined
#define PURR_SHARE_ANSWER_BYTES 4096u // ...and from one
void purr_session_share(purr_session *s, bool on);
// On the machine that runs the server, the players whose machines joined it, by number from 1: how many there are, of
// which `capacity` at most are written to `players`. 0 on a client. In a match with no host, the others in it.
uint32_t purr_session_share_peers(const purr_session *s, uint32_t *players, uint32_t capacity);
// To a player's machine, or from a client to the server (`player` 0). False where nobody is there or has a tool, or `size` is 0 or
// over the longest. What was sent to a machine that leaves, or joins again, is dropped.
bool purr_session_share_send(purr_session *s, uint32_t player, const uint8_t *data, uint32_t size);
// Whether a player's machine is there and has a tool, as far as the connection says
bool purr_session_share_reaches(const purr_session *s, uint32_t player);
// Whether some of what was sent there hasn't been said to have come
bool purr_session_share_waits(const purr_session *s, uint32_t player);
// The next message that came, and whose it is (0: the server's): NULL for none. Its bytes last until the next call.
const uint8_t *purr_session_share_next(purr_session *s, uint32_t *player, uint32_t *size);
// Seconds from the last update until the match is due its next tick: when it
// next needs an update, for a host with nothing else to do meanwhile
// (purr_platform_next_frame). Outside a match, or
// while one starts, a tick at the rate it runs or would start at.
double purr_session_until_tick(const purr_session *s);
// The match this machine runs hasn't begun: its server waits for its first
// player, this machine's own in the first updates after purr_session_start, and
// runs no tick until then, however long an update is. False once it has, on a
// client, and for a match that ended.
bool purr_session_waiting(const purr_session *s);
// What views read, or NULL outside a match.
const void *purr_session_world(const purr_session *s);
// What views draw, blended between ticks (see purr_view_worlds). With ticks
// beside the frame (purr_session_desc.alongside), as of the update it was last
// called after; calls between two updates give the same.
purr_view_worlds purr_session_view(const purr_session *s);
// The world the last match left, once this session is in none: until its next match, in a game that marks what a match
// comes to (purr_game.match_result, which reads it), and NULL in any other. However the match ended for this machine.
const void *purr_session_over(const purr_session *s);
// purr_client_ease_seconds of the session's client
float purr_session_ease_seconds(const purr_session *s);
// purr_client_keep_differences for the session's client, the ones it makes later included, and
// purr_client_difference_of of it: false on a machine that hosts the match, whose world is the server's
void purr_session_keep_differences(purr_session *s, bool on);
bool purr_session_difference_of(purr_session *s, purr_client_difference *out);
// Whether the match this machine runs has its ticks beside the frame from now
// on (purr_session_desc.alongside), as a new build's settings may say. Turned
// off, the tick that runs beside this frame has ended when it returns.
void purr_session_set_alongside(purr_session *s, bool alongside);
// What the last tick that ran beside the frame took on its thread, in
// nanoseconds, and how many have ended: for a host that says where a frame's
// time goes, as the update that began it took none of it. 0 with none yet.
uint64_t purr_session_alongside_ns(const purr_session *s, uint32_t *ended);
// In a sharded match, what views draw beside it: each other shard this
// machine follows, its own entities, as purr_session_view has the home's (see
// purr_view_use). Up to `capacity` of them, with which shard each is, and how
// many there are; 0 for a match that isn't sharded.
uint32_t purr_session_views(const purr_session *s, purr_view_worlds *out, uint32_t *shards, uint32_t capacity);
#define PURR_SESSION_VIEWS 64u // The most a sharded game's frame draws beside its own (purr_frame_shards)
// An area of a sharded match this machine watches wherever its player is
// (Session.Watch): it follows the shards owning it, which views then draw.
// NULL stops. It holds across matches; a match that isn't sharded has all of
// itself anyway.
void purr_session_watch(purr_session *s, const purr_shard_box *area);
// What the match sent since the host last took it, for the game's local
// handlers (purr/events.h): the host hands it to the game's local state before
// each frame (purr_local_events, purr_host_game.events), which empties it.
// It's the same log for every match the session is in, empty outside one. A
// session records nothing until this is first called, and nothing more for a
// host that stopped taking what's in it.
purr_event_log *purr_session_events(purr_session *s);
// Whether any of those handlers waits for confirmation now, which a host whose handlers come and go says: where none
// does, the server keeps none of what such handlers hear for this machine (purr_game.verified_event). Until it's said,
// there may be some.
void purr_session_hears_verified(purr_session *s, bool hears);
void purr_session_mark_presented(purr_session *s);
// The server's world, on the machine that runs it; NULL elsewhere.
const void *purr_session_server_world(const purr_session *s);
// ...and its server (a match not sharded): what the host calls purr_server_ban
// and the like on, or reads its recovery state from. NULL elsewhere.
purr_server *purr_session_server(purr_session *s);
purr_session_status purr_session_status_of(const purr_session *s);
// The next thing that happened since the last call, oldest first.
bool purr_session_next_event(purr_session *s, purr_session_event *event);
// The Disconnecteds alone, for a reader beside the one of the events: `heard` is how many it has heard, from 0, which
// this moves on. What was said with the next ("" for nothing) and why; NULL for no more. The last PURR_SESSION_GONE
// are kept. What it returns stays until that many more.
#define PURR_SESSION_GONE 16u
const char *purr_session_next_gone(const purr_session *s, uint32_t *heard, purr_disconnect_reason *reason);
// Who joined the match or left it, each time they did, in the ticks confirmed on this machine since it was last asked:
// true with the next, oldest first. `heard` is how far it has heard, from {0}, which this moves on. The last
// PURR_SESSION_CAME are kept. Of a match that's new to `heard` nothing is told that came before: who is in it by then is
// its confirmed world's to say, as for a sharded game, of which this tells nothing.
#define PURR_SESSION_CAME 64u
typedef struct purr_session_came {
    uint64_t match;
    uint32_t count;
} purr_session_came;
bool purr_session_next_player(const purr_session *s, purr_session_came *heard, purr_player_id *player, bool *joined);
// The world of the last tick confirmed on this machine, NULL outside a match. What's drawn as confirmed
// (purr_view_worlds.verified) may be a few ticks behind it.
const void *purr_session_confirmed_world(const purr_session *s);
// The shards of a sharded match on this machine (purr/shards.h), for tests
// and tools; NULL for any other session.
struct purr_shards *purr_session_shards(const purr_session *s);
// A sharded match on this machine whole, to go on in another program (a web
// build's hot reload): a checkpoint of every shard (purr_shards_save) and
// this machine's player's cookie. NULL elsewhere, or when it isn't quiet
// (purr_session_can_reload); bytes to free().
uint8_t *purr_session_save_shards(const purr_session *s, uint32_t *size, uint64_t *cookie);
// ...and the match going on from them, its worlds carried over to this
// build's layout first if need be (purr_shard_checkpoint_rewrite): every
// shard, and this machine's player back in it as themselves.
void purr_session_start_shards_from(purr_session *s, const uint8_t *data, uint32_t size, uint64_t cookie, double now);
// Whether another build can take over now (purr_session_set_game,
// purr_session_migrate). Always, but in a sharded match on this machine: all
// its shards change build at once, at a moment nothing the old build wrote is
// on its way between them (purr_shards_quiet). A host waits for one. Never in
// a match with no host, whose players agree on it (purr_session_rebuild).
bool purr_session_can_reload(const purr_session *s);
// Whether this machine is in a match with no host (purr_session_join_consensus):
// everyone in it runs the same build.
bool purr_session_hostless(const purr_session *s);
// Whether this player came to such a match late and isn't in it yet: the ticks it had before are run first, on the
// leading thread of a pool that has one (purr_jobs.lead). A host that runs whole updates on that thread runs them on
// its own while this is true.
bool purr_session_comes_late(const purr_session *s);
// Asked each frame by a host that has `next` ready: true once it can take over,
// which it then does before the next update. In a match with no host it says
// so to the others, and that is right after the tick by which everyone in it
// said they have the same simulation ready: every machine changes at that
// tick, to another data layout too. A build with the simulation that runs goes
// in at once. Elsewhere it is purr_session_can_reload. For a developer's
// machine: a game that ships never calls it.
bool purr_session_rebuild(purr_session *s, const purr_game *next);
// Why that is never true for `next` in the match this session is in, for a setting that a match with no host keeps as it
// was opened: a clause without a full stop. NULL for a build that can go in.
const char *purr_session_rebuild_refusal(const purr_session *s, const purr_game *next);
// Before a host lets go of a build it asked that of: true once nobody can go
// by it any more. False while they still may, or as they agreed on it, and
// then it has to be put in.
bool purr_session_rebuild_take_back(purr_session *s);
// Whom that waits for: a bit a player (their number less one), this machine's
// left out. `without`: they haven't said they have the build this machine has
// ready. `with`: they have one ready this machine hasn't.
typedef struct purr_rebuild_wait { uint64_t without, with; } purr_rebuild_wait;
purr_rebuild_wait purr_session_rebuild_wait_of(const purr_session *s);
// Runs another build of the same game from now on: new code with the same
// data layout (the same hash), for hot reloading. The match goes on, every
// shard of a sharded one.
void purr_session_set_game(purr_session *s, const purr_game *game);
// Hot reloading can add or remove correction attributes without changing the
// simulation layout. Refresh the optional presentation callback with its table.
void purr_session_set_view_corrector(purr_session *s, purr_view_correct_fn correct_views);

// What records the match this machine runs, for a debugger to show its ticks
// again and replay them (purr/timeline.h). `begin` says it's recorded from
// `world`, as it is before tick `tick` (ticks its server ran so far): when the
// recorder is set while a match runs, as a match starts here, as this machine
// takes over another's, and as a build of another data layout carries the
// match over. Then `tick` after each tick the server runs: its journal record
// (purr_server_desc.journal) and the world after it. Both are called on the
// thread updating the session, the world and bytes theirs only for the call.
// Sharded matches aren't recorded.
//
// A match another machine runs is recorded here too where the game hides
// nothing from its players (no visibility): this machine is sent all that
// goes into a tick, so `begin` and `tick` are told as on the server's machine,
// each tick it confirms with a journal record made of the frame it was sent
// (purr_replay runs it again), beginning again where a world came whole.
//
// Where the game hides state, in a match with no host (purr_session_hostless),
// or where the recorder has no `tick`, such a match has no journal here, so
// it's followed rather than recorded: `verified` (optional) says each tick
// this machine has had confirmed, once, with the world after `tick` ticks as
// this machine has it (what its player may have of it, in a game that hides
// state) and, in `heard`, what the tick that made it sent for the game's local handlers
// (purr/events.h), where the session's host takes those (purr_session_events);
// NULL or empty otherwise. Ticks come in order while they follow one another;
// one that isn't the tick after the last told (the first, a world that came
// whole, ticks confirmed faster than they're kept) starts over.
//
// A sharded match, on this machine or another, is followed the same way, as
// this machine's player has it: `verified` says its home shard's world at each
// tick (whichever shard its home is then), and `beside` (optional), right
// after it, the worlds of the other shards it follows, as each was confirmed
// at that tick, or at its latest before it: what a frame draws beside the
// home's (purr_session_views), with which shard each is.
typedef struct purr_session_recorder {
    void *user;
    void (*begin)(void *user, const void *world, uint32_t tick);
    void (*tick)(void *user, uint32_t tick, const uint8_t *record, uint32_t size, const void *world);
    void (*verified)(void *user, uint32_t tick, const void *world, const purr_event_log *heard);
    void (*beside)(void *user, uint32_t tick, uint32_t count, const void *const *worlds, const uint32_t *shards);
} purr_session_recorder;

// Copied; NULL stops recording.
void purr_session_record(purr_session *s, const purr_session_recorder *recorder);

// Whether the match the session is in is told to a recorder by `verified`, as
// one that's followed, whatever else the recorder takes.
bool purr_session_follows(const purr_session *s);

// Players on other machines in the match this machine runs (connected, or
// joining); 0 for none, and on a client. In a sharded match here, the players
// its root has but this machine's.
uint32_t purr_session_remote_players(const purr_session *s);

// The match this machine runs goes on from `world` (a world of it, such as
// one a recorder kept: copied), its ticks numbered on from where they are: a
// debugger's "continue from here". Which commands are in it stays the
// match's as it is (purr_game.keep_commands), so a command of the ticks let
// go doesn't come again and none on its way is lost: the world it goes on
// from is `world` with that, which the recorder isn't told of
// (purr_timeline_cut takes it). This machine's player takes it at once;
// other machines receive the replacement before new frames. With world_tick,
// recorder ticks subtract the ticks cut from this session on both hosts and
// guests. False, changing nothing, on a client or in a sharded match.
bool purr_session_rewind(purr_session *s, const void *world);

// The same, with `edit` run on the match's own world once it's `world`'s, before anyone is sent it: a debugger's
// change of a field, and what the match's handlers do of it. What `edit` puts in `events` goes to this machine's
// local handlers as its next tick's does; another machine's hear the fields that aren't as they had them
// (purr_game.hear_changed).
typedef void (*purr_session_edit_fn)(void *user, void *world, purr_event_log *events);
bool purr_session_edit(purr_session *s, const void *world, purr_session_edit_fn edit, void *user);

#define PURR_ROOM_EDIT_BYTES 16384u // The longest edit
typedef enum purr_room_edits_state {
    PURR_ROOM_EDITS_NONE,   // It's in no room's match, or this machine makes none
    PURR_ROOM_EDITS_WAIT,   // Not yet: it's joining, or the room is taking in another build, or its match is over
    PURR_ROOM_EDITS_OTHERS, // Somebody in the room is in no editor
    PURR_ROOM_EDITS_OPEN,   // It can edit
} purr_room_edits_state;
// Whether this machine can edit the room's match now. `without`, where it isn't NULL, gets the others in it who are in no
// editor, as far as this machine heard: a bit each, the first player's the lowest
purr_room_edits_state purr_session_room_edits(const purr_session *s, uint64_t *without);
// Edits the room's match: `data` is what every machine's `apply` gets, once the room has closed a tick with it. One of
// the same `key` that hasn't gone out yet is replaced, so a value that's dragged goes as fast as the room takes it. One
// that comes too late, as somebody in no editor joined, changes nothing on any machine. False: it can't be now
// (purr_session_room_edits), it's empty or too long, or too many wait
bool purr_session_room_edit(purr_session *s, uint64_t key, const uint8_t *data, uint32_t size);
// This machine's edits that its confirmed world doesn't have yet, from the first asked: NULL after the last
const uint8_t *purr_session_room_edit_waits(const purr_session *s, uint32_t index, uint32_t *size);

// Makes `to`, a zeroed world of the new build, from `from`, a world of the old.
typedef bool (*purr_migrate_fn)(void *user, const void *from, void *to);

// The same, for a build with another data layout: `migrate` carries the
// match's world over to it, on the machine that runs the server, and the last
// world the server confirmed on a client of another machine. This machine's
// own player takes its server's world. Players stay where they are. A client's
// ticks ahead of the server run again, and a world that came out different
// from the server's is sent again, as when a client goes wrong. A sharded
// match carries every shard over, and every shard this machine follows. False,
// changing nothing, if `migrate` fails, there isn't the memory, or a sharded
// match on this machine isn't quiet (purr_session_can_reload).
bool purr_session_migrate(purr_session *s, const purr_game *game, purr_migrate_fn migrate, void *user);

// What local code asked for, with Session.Start, Join, Connect, Leave, Open,
// Close, Kick, KickAll, Ban, Unban, End, Watch and Unwatch, and Clipboard.Copy
// and Application.Quit, which aren't the session's but go to the host the
// same way.
typedef enum purr_session_request_kind {
    PURR_REQUEST_NONE,
    PURR_REQUEST_START,
    PURR_REQUEST_JOIN,    // A room, by its code
    PURR_REQUEST_CONNECT, // A machine, by its address
    PURR_REQUEST_LEAVE,
    PURR_REQUEST_OPEN,    // Other machines can join the match this machine runs
    PURR_REQUEST_CLOSE,   // ...and no longer
    PURR_REQUEST_KICK,    // A player, with a message
    PURR_REQUEST_KICK_ALL,
    PURR_REQUEST_END,     // The match this machine runs ends, for everyone
    PURR_REQUEST_COPY,    // Text onto this machine's clipboard
    PURR_REQUEST_WATCH,   // An area of a sharded world this machine sees wherever its player is (purr_session_watch)
    PURR_REQUEST_UNWATCH, // ...and no longer
    PURR_REQUEST_BAN,     // A player, with a message: kicked, and kept out for the rest of the match
    PURR_REQUEST_UNBAN,   // ...and let in again
    PURR_REQUEST_QUIT,    // The program ends after this frame (purr_platform_quit)
} purr_session_request_kind;

#define PURR_DEFAULT_PORT 7777u
// Session.Open() with no port: the network's own. Purr's UDP takes PURR_DEFAULT_PORT; a network the program
// this runs inside supplies takes its transport's own (Unity's UDP Transport's Server Port), as a port of 0 is
// none to listen on that others could find
#define PURR_PORT_UNSAID 0u
// ...and of a start: this machine runs the match with no player of its own in it (purr_session_play)
#define PURR_START_UNPLAYED 1u

typedef struct purr_session_request {
    uint32_t kind;
    uint32_t port;          // Open: the port to take players on, PURR_PORT_UNSAID for none said. Connect: the
                            // server's, unless `text` has one. Start: PURR_START_UNPLAYED, or 0
    purr_player_id player;  // Kick, Ban and Unban: whom
    char text[PURR_MESSAGE_BYTES]; // Join: the room's code. Connect: the server's address, "host" or "host:port".
                                   // Kick, KickAll and Ban: the message. Copy: the text
    purr_shard_box area;           // Watch: the area
} purr_session_request;
