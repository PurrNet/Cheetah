#include "purr/session.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/engine.h"
#include "purr/page.h"
#include "purr/sha256.h"
#include "purr/pack.h"
#include "purr/shard.h"
#include "purr/hosting.h"
#include "purr/shard_client.h"
#include "purr/shards.h"
#include "purr/preparation.h"
#include "purr/storage.h"
#include "purr/text.h"
#include "purr/time.h"
#include "purr/worker.h"
#include "event_pack.h"
#include "recipient_delta.h"
#include "recipient_needs.h"
#include "recipient_records.h"
#include "packets.h"
#include "share_stream.h"
#include "skipped_events.h"

// Every datagram starts with a header: "PU", the protocol version and a type.
//
//   HELLO    client: the game's hash, a number for this attempt, its time,
//            its cookie from before, if any, whether it knows the server
//            kicked it last time, whether it has a world to build the
//            match's from, and the longest datagram its network carries
//   WELCOME  server: the attempt's number, the player, the tick rate, its
//            tick, what's being sent: its tick, number, kind, size and number
//            of chunks, the player's cookie, and the longest datagram either
//            sends the other from here (the lesser of the two networks'). In
//            front of a world sent again go the events of the ticks between,
//            for the handlers that wait for confirmation (skipped_events.h)
//   REFUSE   server: why
//   WAIT     server: the attempt's number: who the player is isn't known yet
//            (purr_server_desc.identity), so it goes on saying hello
//   CHUNK    server: a piece of what's being sent, by its number
//   CLIENT   client: times, whether it needs the world (and has one to build
//            it from), the chunks it has of what's being sent, the ticks it
//            has, what its world lacks of the one whose hashes it was sent,
//            and its inputs from the first the server lacks
//   COMMAND  client: its connection attempt, command sequence and copied bytes
//   UPLOAD   client: a chunk of a command too big for a datagram: its
//            attempt, the upload's number, the command's sequence and size,
//            the chunk's index and bytes
//   DOWNLOAD server: a chunk of such a command, on its way to every player
//            before it goes in a tick: its number, size, the chunk's index
//            and bytes
//   SERVER   server: times, its tick, the newest input it has of the player's
//            (from its tick), how long their inputs waited for the ticks it
//            last ran, what it has of the player's upload (in a game with
//            commands), pieces of the ticks the player lacks, each by how
//            many ticks back it is and whether it's without the inputs the
//            player was told before, and the others' inputs of the ticks to
//            come that reached it since (early_tell)
//
// Times are milliseconds, kept to 16 bits: they only measure round trips and
// order a side's datagrams, which are never seconds apart on a connection that
// hasn't timed out. Numbers that are mostly small go as varints.
//   BYE      either: leaving; the server's says whether the match ended, or
//            goes on with another machine as its server, or the player was
//            kicked or banned, with the message
//   HANDOVER server, with host migration: its room's code and key, its own
//            player, whether it's open, the players in the match and their
//            cookies' digests, those banned with theirs and their messages,
//            numbered so a client keeps the newest, and in parts when a match
//            has more players than one datagram holds
//
// Nothing is sent reliably as such: each side says what it has, and the other
// sends what's missing again until it does.
//
// A tick goes to a player in a few datagrams in a row, so a lost datagram
// costs nothing: as many as keep a tick from being lost in all of them more
// than once in FRAME_LOST_ONE_IN, by the share of the server's datagrams the
// player's CLIENTs say it didn't read (each says how many SERVERs it has read
// so far, and echoes the time of the last). After those a tick goes again
// only once a CLIENT shows it lost: the player read a datagram of a later
// update than the tick's last and still says it hasn't the tick (the ticks it
// has: the one it's at and the 63 after, a bit each). So a tick lost in every
// copy costs a round trip, and one whose acknowledgements are lost too goes
// again once it should have been acknowledged (resend_after).
// The last of a tick's datagrams has it without the inputs the player was told
// before (early_shorten), so telling them early costs little. See send_frames.
//
// Over a connection that brings everything, as a WebSocket does (purr_transport.reliable), copies would only wait with
// what they copy, behind the packet that was lost: a tick and an input go once, and the rest again only when it's
// likelier that the connection was lost and made again (RELIABLE_AGAIN). Both ends' connections have to be such:
// each says whether its own is (HEADER_RELIABLE_BIT).
//
// A tick, as the server sends it (a "frame"): the hash of the world after it,
// which of the rest it has (FRAME_*), the players who joined or left before
// it (and, in a game that keeps them, what the host's network calls one:
// EVENT_NUMBER), and the inputs that changed for it: a bit per slot (players,
// then the
// server: a set of them, as a varint of as many bits as it takes, so a match
// of a few players takes a byte) and each input in slot order, as what differs from the slot's input
// as the world keeps it before the tick (purr_game.write_input_delta). A
// CLIENT's inputs go the same way, each but the first from the one before it:
// the ones the server hasn't said it has that can still be in time for their
// ticks, by how long it says this machine's inputs wait (send_client).
// A slot without one keeps its last input, on every machine, whether it didn't
// change or didn't arrive in time; a second set of bits says which ones were
// late, so a client knows whether its prediction held. A player's leave lets go
// of theirs (purr_game.player_left).
// Commands follow in the server's selected order, each with its authenticated
// sender, sequence and bytes, or, for one too big for a datagram, the number
// of the download every player was sent it as. They are never guessed by
// repeating an input.
//
// A command's channel is its type's (purr_game.check_command): the default,
// one of the game's own, or none (PURR_COMMAND_UNORDERED). Each player's
// commands are in order within a channel, by a sequence of their own, and
// in no order against another channel's: the server holds one back only for
// an earlier command of its channel. An unordered command goes in whichever
// tick it arrives, once: the world keeps a window of the ids it applied.
//
// A big command (over PURR_COMMAND_BYTES, or over what a datagram of its
// connection has room for: command_whole) goes up in chunks (UPLOAD), which
// the server acknowledges in its SERVER datagrams, as a CLIENT does a world's.
// Whole, it waits in the player's queue like any other. When its turn comes,
// the server first sends its bytes down to every player in the match
// (DOWNLOAD, acknowledged in CLIENTs), paced under the frames, and puts it in
// a tick once they all have them: the tick's frame names the download, so a
// tick is never held up by a transfer, and a player who joins later with a
// world from before that tick is sent the download with the ticks it lacks.
//
// The world goes as a delta (purr/delta.h), in chunks. A player with no world
// gets all of it. One with a world to build it from (its own, gone wrong, or
// the last one it had of a match that changed hands) first gets the hashes of
// the world's pages, says which of them its world lacks, and gets those.

#define MAGIC 0x5449u // "TI"
#define PROTOCOL 45u
#define HEADER_CONNECTED_BIT 0x80u
// On a CLIENT's or a SERVER's type: its sender's own connection brings everything (purr_transport.reliable). Two
// machines that meet through a relay each know their own way to it alone, and what either says arrives only where
// both do.
#define HEADER_RELIABLE_BIT 0x40u
// On a CLIENT's type: handlers on its machine wait for confirmation, so what they've yet to hear is kept for it
// (skipped_events.h)
#define HEADER_CONFIRMED_BIT 0x20u
#define HEADER_TYPE 2u // Where a connected datagram's type is, after MAGIC

// CHUNK flags: bits 0..1 name a self-describing repair transfer (no WELCOME: 1 SEND_CLIENT_REPAIR,
// 2 SEND_CLIENT_HASHES, 3 SEND_CLIENT_PATCH; 0: described by WELCOME), bit 2 is snapshot_stream,
// bit 3 marks a multi-chunk repair (total_size follows tick), bit 4 marks a non-zero chunk index.
enum {
    CHUNK_REPAIR_MASK = 3u,
    CHUNK_REPAIR_STREAM = 4u,
    CHUNK_MULTI = 8u,
    CHUNK_HAS_INDEX = 16u,
};
// Client-state / repair payload envelope flags (first byte of SEND_CLIENT_WORLD / REPAIR / PATCH):
// bits 0..1 codec (0 full/delta projection, 1 hash-offer patch, 2 client_changes from base, 3 from own_run),
// bit 2 has base (span = to - base_tick follows), bit 3 has target 8-byte hash (omitted on codec 2/3 when the
// client already holds frame to - 1), bit 4 has destroyed list, bit 5 has packed journal, bit 6 has alike mask.
enum {
    CLIENT_ENV_CODEC_MASK = 3u,
    CLIENT_ENV_HAS_BASE = 4u,
    CLIENT_ENV_HAS_HASH = 8u,
    CLIENT_ENV_HAS_DIED = 16u,
    CLIENT_ENV_HAS_EVENTS = 32u,
    CLIENT_ENV_HAS_ALIKE = 64u,
};

enum { MSG_HELLO = 1, MSG_WELCOME, MSG_REFUSE, MSG_CHUNK, MSG_CLIENT, MSG_SERVER, MSG_BYE, MSG_HANDOVER, MSG_COMMAND,
       MSG_UPLOAD, MSG_DOWNLOAD, MSG_PACKET_TYPES, MSG_PACKET, MSG_SPARE, MSG_SHARE, MSG_WAIT };
// What a SERVER says of the player's upload: nothing, the chunks it has of
// one on its way, or that one is whole (and the number of its download)
enum { UPLOAD_NONE = 0, UPLOAD_PART = 1, UPLOAD_WHOLE = 2 };
enum { REFUSE_OTHER_GAME = 1, REFUSE_FULL = 2, REFUSE_CLOSED = 3, REFUSE_DENIED = 4 };

// What stays where it is in every protocol from 29 on, so that two builds of any of them that can't play together say
// why (purr_simulation_difference) where a join would otherwise wait for an answer until it timed out:
//   every datagram   u16 MAGIC at 0, u8 its protocol at 2, u8 its type at 3
//   a HELLO          MSG_HELLO at 3, u64 its game's layout hash at 4, 32 bytes of its simulation at 12, u32 its nonce at
//                    FIXED_HELLO_NONCE: FIXED_HELLO bytes at least
//   a REFUSE         MSG_REFUSE at 3, u32 the HELLO's nonce at 4, u8 why at 8 (REFUSE_*), and after REFUSE_OTHER_GAME
//                    the host's parts (purr/simulation_parts.h), the whole no longer than the HELLO it answers
// A server answers a HELLO of another protocol with REFUSE_OTHER_GAME and the part of its parts every build reads
// alike (purr_simulation_parts_write's fixed_only), and a client takes a refusal of any protocol by its own nonce
// until it's welcomed, the rest of the datagram unread.
#define FIXED_HELLO_NONCE 44u
#define FIXED_HELLO 48u
#define FIXED_REFUSE 9u
_Static_assert(MSG_HELLO == 1 && MSG_REFUSE == 3 && REFUSE_OTHER_GAME == 1, "a HELLO and a refusal are told apart by "
               "the same types in every protocol");
// The HELLOs refused as another game's that a server remembers, so a joiner is counted once however many it sent
#define REFUSED_KEPT 8u
// A number is what the host's network calls a player (purr_transport.number, purr_server_desc.local_number), said
// before the player's join and again whenever it changes, to a game that keeps it (purr_game.player_numbered)
// A replacing join is one by somebody else than whoever had the number (purr_game.player_replaced, then the join)
enum { EVENT_JOIN = 1, EVENT_LEAVE = 2, EVENT_NUMBER = 3, EVENT_JOIN_REPLACING = 4 };

// A join or leave and the tick that has it: NO_TICK for a join that none has yet
#define NO_TICK UINT32_MAX
typedef struct change {
    uint32_t tick;
    uint32_t player;
    uint8_t kind;
} change;

// KICKED and BANNED: then the message's length and bytes. HANDOVER: the
// server left, and the match goes on with another machine as its server.
enum { BYE_LEFT = 0, BYE_ENDED = 1, BYE_KICKED = 2, BYE_HANDOVER = 3, BYE_BANNED = 4 };
enum {
    HELLO_KNEW_KICK = 1, // It heard it was kicked from this server: the server takes it again
    HELLO_HAS_WORLD = 2, // It has a world to build the match's from
    HELLO_CAN_START = 4, // ...or can start the match itself to have one (purr_game.pure_start)
};
enum {
    CLIENT_WANTS_WORLD = 1, // It has none, or its own went wrong, or it's taking the one coming
    CLIENT_HAS_WORLD = 2,   // ...and can build it from what it has
    CLIENT_LACKS = 4,       // What its world lacks of the one whose hashes it was sent follows
    CLIENT_CAN_START = 8,   // ...or from a match it starts itself
    CLIENT_ASSETS = 16,     // Its exact current asset-pack digest follows the flags.
    CLIENT_REPAIR = 32,     // An exact historical projected tick needs correction.
    CLIENT_REPAIR_STREAM = 64, // Continuation of a bounded coalesced repair stream.
    CLIENT_JOURNALS = 128,  // It's to be sent what each tick journals for it whole: see FRAME_LOCAL_EVENTS
};
// What a CLIENT says, when asking for a repair (CLIENT_REPAIR, always of frame_ack + 1), of its own run of the ticks
// since the world it confirmed (own_run), which the server then sends no more of than came out otherwise:
// OWN_NONE (0): nothing, send all that changed; OWN_SAID (1): already sent, wait until resent; otherwise a header byte
// whose low 4 bits encode 2 + log2(groups) (2..10 for 1..256 groups), with optional multi-tick span, sparse non-zero
// journal digests, and sparse non-zero 16-bit group sums. Before it, a byte: how many entities it has, as the power of
// two that holds them, which the names in a repair are long enough for (purr_game.client_rows).
enum {
    OWN_NONE = 0,
    OWN_SAID = 1,
    OWN_FOLLOWS = 2,
    OWN_GROUPS_MASK = 0x0Fu,
    OWN_HAS_JOURNALS = 0x10u,
    OWN_SPARSE_SUMS = 0x20u,
    OWN_MULTI_TICK = 0x40u,
};
#define OWN_TICKS 32u // The most ticks such a run goes over
#define ROWS_MOST 32u // The most a CLIENT may say there: a world has room for no more (purr_location)
// Compact top-level CLIENT flags (protocol 30): omits optional fields when idle/equal.
// Bits 6..7 encode input count 0/1/2 inline, or 3 when a u8 count follows; bit 5 (INPUT_DELTA)
// with bits 6..7 == 0 encodes 3 delta-coded inputs without an extra count byte.
enum {
    CLIENT_PKT_EXT = 1,
    CLIENT_PKT_CHUNK = 2,
    CLIENT_PKT_MASK = 4,
    CLIENT_PKT_DOWNLOAD = 8,
    CLIENT_PKT_VERIFIED_SAME = 16,
    CLIENT_PKT_INPUT_DELTA = 32,
    CLIENT_PKT_INPUTS_SHIFT = 6,
};
// Compact SERVER flags (protocol 30): omits held_ms, upload and unchanged waited, and packs
// 0/1/2 pieces inline in bits 3..4 (3 means a u8 pieces byte follows before pieces).
enum {
    SERVER_HAS_HELD = 1,
    SERVER_HAS_UPLOAD = 2,
    SERVER_HAS_WAITED = 4,
    SERVER_PIECES_SHIFT = 3,
    SERVER_PIECES_MASK = 0x18u,
    SERVER_ECHO_OK = 32,
    SERVER_HAS_INPUT_BASE = 64,
    SERVER_OWES = 128, // How many ticks it is behind the time and will still run follow (keep_owed)
};
// What a frame has after its hash, most often nothing: the players who joined
// or left, a bit per slot whose input changed, and one per slot whose was late.
enum { FRAME_EVENTS = 1, FRAME_INPUTS = 2, FRAME_LATE = 4, FRAME_COMMANDS = 8, FRAME_DESTROYED = 16,
       FRAME_REPAIR = 32, FRAME_LOCAL_EVENTS = 64, FRAME_SHARD = 128 };
#define FRAME_AFTER_INPUTS (FRAME_COMMANDS | FRAME_SHARD | FRAME_DESTROYED | FRAME_LOCAL_EVENTS)
// FRAME_LOCAL_EVENTS, where the match hides state: what the tick journaled for the player (purr_game.tick_client_events),
// which none of its frames has where that's nothing. A client's own run of the tick makes the same journal where its
// world has all the tick used (tick_own_events), and then the server says no more than its hash: a varint 0 and
// JOURNAL_DIGEST bytes. A client whose own journal is another asks for the tick as a repair, which has the server's.
// Else the journal itself: a varint of its packed bytes (purr_events_pack) << 1, | 1 where it has what the server ran
// and this player's machine doesn't (a command it isn't told of, another shard's messages), and those bytes. Such a
// tick always goes whole, and every tick does to a client that says so (CLIENT_JOURNALS): one starts so, asks for hashes once
// JOURNALS_ALIKE whole ones in a row were what it made itself, and goes back when one it was sent the hash of wasn't,
// for twice as many each time. So a game whose players can't make them pays no round trips to find that out.
#define JOURNAL_DIGEST 4u
#define JOURNALS_ALIKE 8u
#define JOURNALS_ALIKE_MOST 128u
// What's being sent: the world, as a delta, or the hashes of its pages, to
// learn which of them the player's world lacks. The hashes come after how the
// match started: one of START_*, Time.dt's bits, the match's seed in a game
// that has one (purr_game.seeded) and, for START_GIVEN, the game's purr_start.
enum { SEND_WORLD = 0, SEND_HASHES = 1, SEND_CLIENT_WORLD = 2, SEND_CLIENT_REPAIR = 3,
       SEND_CLIENT_HASHES = 4, SEND_CLIENT_PATCH = 5 };
#define CLIENT_HASH_MIN_BYTES (128u * 1024u) // Small repairs avoid another round trip.
enum { START_UNKNOWN = 0, START_MAIN = 1, START_GIVEN = 2 };

// Which assets the game has here (purr_game.pack_digest), zeros for none
static void assets_of(const purr_game *g, uint8_t digest[32])
{
    if (g->pack_digest) g->pack_digest(digest);
    else memset(digest, 0, 32);
}
// purr_client.need_snapshot, beside false and true: it asks for the world again because it found its own
// otherwise than the server's
enum { WORLD_DIFFERS = 2 };
// WELCOME_EVENTS: in front of the world are the events of the ticks this player never ran (purr_skipped_pack)
enum { WELCOME_REWIND = 4, WELCOME_CUT = 8, WELCOME_EDIT = 16, WELCOME_EVENTS = 32 };
#define LACKS_BYTES 512u // The most a CLIENT says about what its world lacks: past that, it lacks the rest

// The server's input is the slot after the players': how many the game takes
// (purr_game_players), which servers and clients keep as `players`.
#define PREDICTION_SECONDS 1.0 // How far a client runs ahead of the last tick it knows, at most
#define RESIM_BUDGET 0.004     // Seconds an update a client may spend running predicted ticks again, on the whole, unless its desc says
#define ROLLBACK_FRAMES 1.0    // Frames (the time between its updates) one rollback may take, and never less than the budget
#define LOAD_SECONDS 1.0       // Over how long what running ticks again costs an update is averaged
#define EASE_MOST 0.075        // The longest half-life an error views ease out has, in seconds (purr_client_ease_seconds)
#define LONG_TICKS 1.5         // Ticks' time that a client's ticks take a frame, on the whole, for it to send its inputs before them (inputs_first)
#define LONG_SECONDS 0.5       // ...over about this long
#define LEAD_SECONDS 0.5       // How long the most a client was ahead of what's confirmed counts for what a rollback would run again
#define ROOM_SHARE 0.9         // The share of what it may take that a rollback, and the whole, must stay within for the delay to come back
#define ROOM_SECONDS 0.5       // How long a predicting client has to have had that room before it takes a tick of input delay back
#define COST_STALL 4.0         // A tick that took more times its mean than this was the machine stalling: it counts as that many ticks
#define LEVEL_TICKS 2u         // Ticks a client may be behind what the server said it ran and still be level with it, for the lead to count
#define LEAD_SETTLED 2.0       // Ticks its lead may be from what it's been of late and count as settled, for a tick of delay more
#define ROLLBACK_SECONDS (1.0 / 60.0) // The least one rollback may take, however short the frames: a 60th of a second
#define QUIET_SECONDS 2.0      // With no rollback for this long, nothing says the delay is still needed: it comes back a tick at a time
#define COLD_SECONDS 1.0       // A rollback in a client's first second with a world isn't measured: everything is cold, and it's catching up
#define REPLAY_SAMPLES 5       // Rollbacks' first ticks whose median is what one costs
#define FAR_STALE_SECONDS 0.25 // How old far entities may get in predicted ticks a confirmed tick keeps (purr_game.near_same)
#define FILTER_HOLD_SECONDS 0.25 // How long a game's filter has to say no before what it's of is left out (purr_game.ask_filters)
#define GUESS_SECONDS 0.15     // How long a client guesses that another player's input stays as it was, unless its desc says
#define SLACK_SECONDS 5.0      // How long a client that never predicts has to have had room to spare before it takes input delay back
#define SLACK_TICKS 3          // Ticks a frame has to come before its tick is due to count as room to spare
#define HISTORY_SECONDS 4.0    // How long the server keeps ticks to send again, and a client keeps ticks ahead
#define HISTORY_MOST 8u        // ...times this at most, for a player catching up with a world it was sent; past that, the world again
#define FIRST_RING 8u          // Snapshots a client starts with; more as it runs further ahead
// A datagram is as long as the networks at a connection's two ends both carry (its `limit`: each transport's
// purr_transport.datagram, the client's said in its HELLO and the lesser of the two in the server's WELCOME), and
// what goes in parts (a packed world's chunks, a tick's pieces, a big command's chunks, a handover record's parts)
// goes in parts PART_ROOM bytes shorter than that (its `part`), which is room for any part's own header: the static
// asserts under send_packet. On a network that says nothing a part is CHUNK bytes, the most there is, as it was
// when the number was fixed; piece and chunk indices are varints.
#define PART_ROOM 200u
#define CHUNK (PURR_NET_MTU - PART_ROOM) // Bytes of a part at the most (1,000): what room for one is sized by
#define FRAME_HASH_KEPT 4u               // Of a tick's 8 bytes of hash, those that stay on the server (same_half)
#define FRAME_MOST (256u * CHUNK)        // Bytes of a projected tick before it goes as a repair in its place
#define CHUNKS_PER_UPDATE 64u
// Which chunks a player has past the first it lacks, as a CLIENT says them: this many words of 64 at most, and
// only as many as reach the last it has, so a transfer of a few chunks says a byte.
#define CHUNK_WORDS 8u
// Spare chunks (MSG_SPARE): a player whose network loses datagrams is sent, after each update's worth of a big
// world's or repair's chunks (SPARE_BLOCK of them), a few more, each some of those chunks XORed together, so a
// chunk lost is made again from the rest where it would be asked for and sent again a round trip and a half later
// (a view arriving waits for its last chunk). A spare is of every `stride`th chunk of its block, so chunks sent
// one after another, which a network loses together, are in different ones. How many chunks to a spare goes by
// the loss counted (spare_group); nothing under SPARE_LEAST chunks, or to a player who loses none, has any.
#define SPARE_LEAST 32u
#define SPARE_BLOCK CHUNKS_PER_UPDATE
#define SPARE_GROUP_LEAST 4u
#define SPARE_MOST (SPARE_BLOCK / SPARE_GROUP_LEAST) // Spares to a block, at most
// What a client receives has its memory at once up to this many bytes. The size is the server's to say, so past it
// memory is made as chunks come, for this many of them together, and put in one piece once all have.
#define RECEIVE_AT_ONCE (1u << 20)
#define RECEIVE_BLOCK 16u
#define SPARE_GROUP_LEAST 4u
// Chunks of a big command an update sends, up and down: 16 KB, under the
// inputs and frames, so about a megabyte a second at 60 updates a second
#define COMMAND_CHUNKS_PER_UPDATE 16u
// Bytes of shard messages after which a tick's own frame takes no further big one: what an update sends of a download.
// So what a split world's border says every tick is with its tick, however far away a player is. Only a message bigger
// than this is a download that players have before its tick (dispatch_injected)
#define SHARD_BYTES_PER_TICK (COMMAND_CHUNKS_PER_UPDATE * CHUNK)
#define SHARD_WAITS_SECONDS 0.5 // How much longer than sending it takes such a download waits for the slowest player
#define SHARD_MESSAGE_HEAD 10u // Bytes one takes in a frame beside its own, at the most
#define PUBLISHED_MOST 64u // Players' big commands a server keeps, dispatched or on their way to the players
#define DOWNLOADS_MOST 64u // ...and a client keeps, whole or coming, for the ticks that name them: as many
#define PACKETS_PER_UPDATE 8u
#define FRAME_COPIES 2u      // Datagrams in a row a tick goes to a player in, at the least...
#define FRAME_COPIES_MOST 8u // ...and at most, which is also how many until its first SERVERs are counted
#define FRAME_LOST_ONE_IN 100000.0 // How seldom a tick may be lost in every datagram it went in, by the loss measured
#define LOSS_SERVERS 512u    // SERVERs whose loss is measured at a time: ticks then go in as many datagrams as that takes
#define LOSS_SOON 256u       // ...and in more at once where what's lost of this many, counted apart, takes more
#define SAID_KEPT 256u       // Updates' times a server remembers how many SERVERs it had sent a player by
#define FRAMES_SAID 64u      // Ticks a CLIENT says whether it has, from the one it's at
// Bytes of a datagram ticks' further copies may take: a quarter of the longest the connection's are, 18 KB a second
// at 60 updates on a network that says no limit
#define FRAME_COPIES_ROOM(limit) ((limit) / 4u)
#define INPUTS_SPARE 3u       // Ticks' inputs a CLIENT carries beyond those the server's word says can still be in time, under loss
#define INPUTS_SPARE_QUIET 1u // ...and at steady 0% loss: still masks any single dropped upload packet
#define EVENTS_PER_PLAYER 4u    // Joins and leaves kept before a tick, for each player the game takes
#define CHANGES_PER_PLAYER 4u   // ...and once their ticks ran, for whoever takes the match over from an earlier one (write_changes)
#define EVENT_NUMBER_MOST 5ull  // What a number takes in a frame past a join's bytes; one waits for a player at most
#define PLAYER_SET_BYTES ((PURR_PLAYER_SET_BITS + 6u) / 7u) // Seven bits per wire byte
#define SENT_TIMES 256u         // Times a client sent that it remembers, to measure its ping when one comes back
// Seconds of silence before giving up on the other side: what the machine's own program says (a desc's timeout), or else
// its game's, or else 5. Nobody in the match is given up on where the network says who it lost (purr_transport.says_lost)
static double timeout_of(const purr_game *game, const uint32_t said)
{
    return (double)(said ? said : game->timeout ? game->timeout : PURR_TIMEOUT_DEFAULT);
}

static int32_t late_join_of(const purr_game *game, const int32_t said)
{
    return said ? said : game->late_join ? game->late_join : PURR_LATE_JOIN_DEFAULT;
}
#define JOINING_MOST 0.99f // purr_client_status.join_progress until it's in
#define ENDING_WAIT 1.0 // Seconds a match that ended stays for players who haven't its last tick yet (ending)
#define HELLO_TIMEOUT 2.0 // ...or on one that said hello and never wrote again: it may not be where it said
#define ROOM_TIMEOUT 15.0 // ...or on a room's host before it first answers: WebRTC can take a while to connect,
                          // as can a game's own network (purr/network.h)
// Seconds the players of a match that lost its host have to find each other again, however often the room's next host
// goes too before they reached it. A relay can take 30 to notice that a host's machine is gone, and the room is that
// host's until then: a player who's back in it by then waits there
#define HANDOVER_SECONDS 40.0
#define HELLO_EVERY 0.2 // Seconds between HELLOs until the server answers
#define WAITS 960.0     // The parts of a second a server says an input's wait in: a 16th of a 60th
#define WAIT_MOST 30000 // The longest wait it says, either way...
#define SILENT_SECONDS 0.1 // How long after a player was last heard what it sends is lost, rather than late (gone_quiet)
#define WAIT_UNKNOWN (-WAIT_MOST - 1) // ...and what it says while it has none of the player's inputs to go by
#define EARLY_FRAME (1.0 / 60.0) // Seconds a client that joins a room starts its inputs earlier by, until it knows how long they wait
#define EARLY_LOOK 2.0  // Seconds a client hears how long its inputs wait before it sends them later
#define EARLY_KEEP 10.0 // Seconds of those waits it goes by, and that it sends spare inputs after one was late
#define EARLY_WAITS 512u // ...and the most of them
#define EARLY_FRAMES 1024u // The most of its frames it goes by to know when an input would have been sampled
#define EARLY_LATE_ONE_IN 128u // One input in this many may be late: waiting for the rest would cost every input more (keep_early)
#define EARLY_SPARE 2   // What the rest are early by at the least, in WAITS: about 2 ms...
#define EARLY_ROOM 3    // ...and what they may be over that, as what's measured is never just so
#define EARLY_WAIT_MOST 80.0 // Seconds after going later made inputs late until it's tried again, at the most: from EARLY_KEEP, twice as long each time
#define EARLY_START 1.0 // What it heard in its first second in a match is dropped then: a machine starting up stutters
#define CLOCK_SLOW 0.1  // The share of the time that passes a clock loses, while it has some to lose
#define CLOCK_RECOVER 0.5 // A proven server stall: lose the excess without stopping input sampling
#define CLOCK_EXCESS 0.1  // Seconds beyond even a fresh join's conservative lead before recovering faster
#define MAX_TICKS PURR_TICKS_PER_UPDATE // After a stall a server drops the time instead
#define OWED_SECONDS 0.5 // ...but for this much, which a server others joined runs in the updates after (keep_owed)
#define OWED_WHILE 2.0 // ...unless it hasn't got there after so long: it drops the rest too
#define OWED_TICKS_MOST 127u // The most of it a SERVER says, in a byte
#define CATCH_UP_TICKS 8u // Normal frame allowance for server ticks while a client is behind (catch_up_room)
#define VERIFIED_VIEW_SLACK 0.1 // Seconds of confirmed playback backlog tolerated for ordinary packet bursts
#define VERIFIED_SPARE_SECONDS 3.0 // Confirmed ticks that stood ready in every frame for so long were never needed...
#define VERIFIED_SPARE_KEEP 1.0    // ...but for this many: a packet lost now and then would stop the clock
#define VERIFIED_SPEND 0.1         // They're made up by a clock faster by this share of the time that passes
#define PRESENT_SECONDS 20.0  // How long players of a world a server went on from have to come back
#define RELIABLE_AGAIN 2.0    // Seconds before what went over a reliable connection (purr_transport.reliable) goes again
#define HANDOVER_EVERY 1.0    // Seconds between HANDOVERs, once it's been the same that long

// How far each side looks, in ticks at the match's tick rate.
typedef struct windows {
    uint32_t prediction; // Ticks a client runs ahead of the last one it knows at most
    uint32_t inputs;     // Inputs kept by tick: the prediction, and a little more
    uint32_t history;    // Ticks the server keeps to send again, and a client keeps ahead
} windows;

static windows windows_for(const uint32_t rate)
{
    const uint32_t prediction = (uint32_t)(PREDICTION_SECONDS * rate) > 4u ? (uint32_t)(PREDICTION_SECONDS * rate) : 4u;
    const uint32_t history = (uint32_t)(HISTORY_SECONDS * rate) > 64u ? (uint32_t)(HISTORY_SECONDS * rate) : 64u;
    return (windows){prediction, prediction + 8u, history};
}

// The most worlds a client keeps: with confirmed ticks still to be run or shown, its predicted ones go on past `prediction`
static uint32_t worlds_most(const windows w) { return w.prediction * 2u + 4u; }

// How many ticks a client goes on guessing another player's input by their
// last one (purr_client_desc.guess_seconds), at the match's tick rate.
static uint32_t guess_ticks(const double seconds, const uint32_t rate)
{
    const double ticks = (seconds > 0.0 ? seconds : GUESS_SECONDS) * (double)rate + 0.5;
    return ticks < 4294967295.0 ? (uint32_t)ticks : UINT32_MAX;
}

// Lets go of what a world has, before its memory goes. NULL does nothing.
static void free_world(const purr_game *g, void *world)
{
    if (world && g->free_world) g->free_world(world);
}

// What players share of a cookie for host migration: the first bytes of its
// SHA-256, which nobody can work the cookie back from. 0 for none.
static uint64_t cookie_digest(const uint64_t cookie)
{
    if (!cookie) return 0;
    uint8_t bytes[8];
    for (int i = 0; i < 8; i++) bytes[i] = (uint8_t)(cookie >> (8 * i));
    uint8_t hash[32];
    purr_sha256_of(bytes, sizeof bytes, hash);
    uint64_t digest = 0;
    for (int i = 0; i < 8; i++) digest |= (uint64_t)hash[i] << (8 * i);
    return digest ? digest : 1u;
}

static uint32_t millis(const double t)
{
    return t > 0.0 ? (uint32_t)(uint64_t)(t * 1000.0) : 0u;
}

// Milliseconds as they're sent, in 16 bits, and the time since one of them.
static uint16_t millis16(const double t)
{
    return (uint16_t)millis(t);
}

static uint32_t millis_since(const double now, const uint16_t then)
{
    return (uint16_t)(millis16(now) - then);
}

// A transport's clock, and when the datagram it last gave arrived by it (see
// purr_transport.clock): what a ping is measured by, so it's the network's
// round trip, with no wait for an update in it. A transport with no clock
// goes by the session's time, `now`: a datagram then arrives as it's read.
static double clock_of(const purr_transport *t, const double now)
{
    return t->clock && t->arrived ? t->clock(t->self) : now;
}

static double arrived_of(const purr_transport *t, const double now)
{
    return t->clock && t->arrived ? t->arrived(t->self) : now;
}

static uint64_t ticks_in(const double seconds, const uint32_t rate)
{
    const double n = seconds * (double)rate + 1e-7;
    return n > 0.0 ? (uint64_t)n : 0u;
}

uint64_t purr_ticks_between(const double since, const double now, const uint32_t tick_rate)
{
    return ticks_in(now - since, tick_rate);
}

static void header(purr_writer *w, const uint8_t type)
{
    purr_write_u16(w, MAGIC);
    purr_write_u8(w, PROTOCOL);
    purr_write_u8(w, type);
}

static inline uint64_t session_tag(const uint64_t cookie, const uint32_t nonce)
{
    return cookie ^ purr_hash_end(PURR_HASH_START ^ ((uint64_t)nonce * 0x9E3779B97F4A7C15ull));
}

// Connected traffic proves both the player's cookie and this connection attempt
// in a single 64-bit tag bound to both, saving 5 bytes per datagram.
// Cookies are bearer credentials, not encryption or a MAC for an exposed UDP path.
static void authenticated_header(purr_writer *w, const uint8_t type, const uint64_t cookie, const uint32_t nonce)
{
    purr_write_u16(w, MAGIC);
    purr_write_u8(w, (uint8_t)(HEADER_CONNECTED_BIT | type));
    purr_write_u64(w, session_tag(cookie, nonce));
}

// A CLIENT or a SERVER to `to`, its header just written, says whether this machine's own connection is reliable
static void say_reliable(purr_writer *w, const purr_transport *t, const purr_address to)
{
    if (purr_transport_reliable(t, to)) w->data[HEADER_TYPE] |= HEADER_RELIABLE_BIT;
}

// The datagram's type, or 0 if it isn't ours. `says`: what else is in its type's byte, HEADER_RELIABLE_BIT of a CLIENT and
// a SERVER and HEADER_CONFIRMED_BIT of a CLIENT.
static uint8_t read_header(purr_reader *r, uint8_t *says)
{
    *says = 0;
    if (purr_read_u16(r) != MAGIC) return 0;
    const uint8_t b = purr_read_u8(r);
    if (r->failed) return 0;
    if (b & HEADER_CONNECTED_BIT) {
        const uint8_t type = (uint8_t)(b & ~(HEADER_CONNECTED_BIT | HEADER_RELIABLE_BIT | HEADER_CONFIRMED_BIT));
        *says = b & (HEADER_RELIABLE_BIT | HEADER_CONFIRMED_BIT);
        if ((*says & HEADER_RELIABLE_BIT) && type != MSG_CLIENT && type != MSG_SERVER) return 0;
        if ((*says & HEADER_CONFIRMED_BIT) && type != MSG_CLIENT) return 0;
        if (type == MSG_HELLO || type == MSG_WELCOME || type == MSG_REFUSE || type == MSG_WAIT) return 0;
        return type;
    }
    if (b != PROTOCOL) return 0;
    const uint8_t type = purr_read_u8(r);
    if (r->failed) return 0;
    if (type != MSG_HELLO && type != MSG_WELCOME && type != MSG_REFUSE && type != MSG_WAIT) return 0;
    return type;
}

static inline bool packed_frame_inputs(const purr_game *g)
{
    return g->write_input_delta_bits && g->read_input_delta_bits && g->world_input;
}

static inline bool packed_client_inputs(const purr_game *g)
{
    return g->write_input_bits && g->read_input_bits && g->write_input_delta_bits && g->read_input_delta_bits
        && g->read_input && g->write_input;
}

// Bytes a server or client sent and received over networks. Loopback, a
// machine's own match, isn't one.
typedef struct traffic {
    uint64_t sent;
    uint64_t received;
} traffic;

// The longest datagram a session sizes what it sends on `t` by: what the transport says it carries
// (purr_transport_datagram), and PURR_NET_MTU_LEAST where it says less, which no match is opened or joined on
// (purr_network_match_host, _join); a session handed such a transport all the same hands it nothing longer than
// it said (send_packet).
static uint32_t limit_of(const purr_transport *t)
{
    const uint32_t said = purr_transport_datagram(t);
    return said > PURR_NET_MTU_LEAST ? said : PURR_NET_MTU_LEAST;
}

// What can't be made shorter fits the least a network may say it carries, and a part's own header fits the room a
// part leaves, each counted at its longest (a varint of 32 bits is 5 bytes, of 64 is 10):
enum {
    HEADER_BYTES = 11, // MAGIC, connected type byte and 64-bit session tag (authenticated_header)
    // A CLIENT before its inputs (send_client): its times, flags, optional extended flags and the pack's digest; the
    // chunks it has (a number, the first it lacks, a count and CHUNK_WORDS words); its tick, the ticks it has, the
    // SERVERs it read and the repair it asks for; what its world lacks (a number, a size, LACKS_BYTES); a download's
    // chunks; where its inputs start and how many
    CLIENT_OWN_MOST = HEADER_BYTES + 4 + 1 + 1 + 32 + (5 + 5 + 1 + 8 * 8) + (5 + 10 + 1 + 5) + (5 + 5 + 512)
                    + (5 + 5 + 8) + (5 + 1),
    // ...and the same but for what its world lacks, which it says only from a world's hashes until the world's
    // first chunk (a round trip or so, as it joins or is sent the world again): what an input has room after
    // (purr/net.h's purr_input_room)
    CLIENT_PLAYING_MOST = CLIENT_OWN_MOST - (5 + 5 + 512),
    // A SERVER before its pieces (start_server_packet): its times, flags, how long it held the player's, the ticks it
    // still owes, its tick, the newest input and its wait, an upload's chunks, a count; and a piece's own (how far back, its tick's size,
    // its index)
    SERVER_OWN_MOST = HEADER_BYTES + 2 + 2 + 1 + 5 + 1 + 5 + 5 + 5 + (1 + 5 + 5 + 8) + 1,
    // ...of which what it says after the times, flags, the hold and the ticks owed: what a SERVER with no piece says that the last didn't
    SERVER_SAID_MOST = 5 + 5 + 5 + (1 + 5 + 5 + 8),
    PIECE_OWN_MOST = 5 + 5 + 5,
    CHUNK_OWN = HEADER_BYTES + 1 + 5 + 5 + 5 + 5, // Flags, varint number, optional repair tick & total size, optional index
    SPARE_OWN = HEADER_BYTES + 4 + 4 + 1 + 1, // The transfer's number, the block's first chunk, the stride, the group
    UPLOAD_OWN_MOST = HEADER_BYTES + 5 + 5 + 5 + 5 + 2,   // Its number, the command's sequence and size, the chunk's index and size
    DOWNLOAD_OWN_MOST = HEADER_BYTES + 5 + 5 + 5 + 2,     // Its number, the command's size, the chunk's index and size
    HANDOVER_OWN_MOST = HEADER_BYTES + 4 + 5 + 5,         // The record's version, its size, the part's index
    COMMAND_OWN_MOST = HEADER_BYTES + 5 + 5,              // Its sequence, its size
    COMMAND_ROOM = 32, // What a COMMAND leaves of a datagram for those (command_whole)
};
_Static_assert(LACKS_BYTES == 512u && CHUNK_WORDS == 8u, "CLIENT_OWN_MOST counts these");
_Static_assert(CLIENT_OWN_MOST + 64 <= PURR_NET_MTU_LEAST, "a CLIENT's own part, and an input, fit the least datagram");
_Static_assert(CLIENT_PLAYING_MOST == PURR_CLIENT_BEFORE_INPUTS, "purr/net.h's purr_input_room counts what this file sends");
_Static_assert(HEADER_BYTES + 2u + PURR_MESSAGE_BYTES <= PURR_NET_MTU_LEAST, "a goodbye and its message fit the least datagram");
#define PACKET_TO_BYTES (PURR_NET_MTU_LEAST - HEADER_BYTES - 4u - 5u - PURR_PACKET_BYTES) // Whom one datagram of a packet names
_Static_assert(HEADER_BYTES + 5u + 4u + PURR_PACKET_BYTES <= PURR_NET_MTU_LEAST, "a packet and its sender fit the least datagram");
_Static_assert(PACKET_TO_BYTES >= 128u && PACKET_TO_BYTES < PURR_NET_MTU_LEAST, "a packet and whom it's for fit the least datagram");
_Static_assert(HEADER_BYTES + 1u + 4u * PURR_PACKET_TYPES <= PURR_NET_MTU_LEAST, "the types a machine hears fit the least datagram");
_Static_assert(SERVER_OWN_MOST + PIECE_OWN_MOST <= PART_ROOM, "a tick's piece fits a SERVER with its own part");
_Static_assert(CHUNK_OWN <= PART_ROOM && SPARE_OWN <= PART_ROOM, "a chunk fits its datagram");
_Static_assert(UPLOAD_OWN_MOST <= PART_ROOM && DOWNLOAD_OWN_MOST <= PART_ROOM, "a big command's chunk fits its datagram");
_Static_assert(HANDOVER_OWN_MOST <= PART_ROOM, "a handover record's part fits its datagram");
_Static_assert(COMMAND_OWN_MOST <= COMMAND_ROOM, "a command that goes whole fits its datagram");
_Static_assert(PURR_NET_MTU_LEAST > PART_ROOM && PURR_NET_MTU_LEAST <= PURR_NET_MTU, "a part has bytes");
_Static_assert(PURR_NET_MTU <= UINT16_MAX, "a HELLO and a WELCOME say a datagram's limit in 16 bits");

// Whether a player's input goes on `network`: an input is sent whole in one CLIENT, after the CLIENT's own part
// (send_client), so one that can pack to more than a datagram has left would never be sent, on a match that went
// on with that player's input doing nothing and nothing said. Both ends of a connection have the same game and
// each asks this of its own network as it opens or joins, so the connection's limit, the lesser of the two, has
// the room too. Where it doesn't fit, `why` says the numbers and what to change.
bool purr_session_input_fits(const purr_game *game, const purr_transport *network, char *why, const size_t size)
{
    const uint32_t most = game->max_input_bytes, carries = limit_of(network), room = purr_input_room(carries);
    if (most <= room) return true;
    if (!why || !size) return false;
    const uint32_t needs = most + PURR_CLIENT_BEFORE_INPUTS + (most < 128u ? 1u : 2u);
    if (needs > PURR_NET_MTU) {
        snprintf(why, size, "this game's input can be up to %u bytes, but a match allows at most %u. Make the input "
                 "smaller, and use commands for anything big or sent once", (unsigned)most, (unsigned)purr_input_room(PURR_NET_MTU));
    } else {
        snprintf(why, size, "this game's input can be up to %u bytes, but this network's datagrams of %u bytes have room "
                 "for only %u. Make the input smaller, or use a network with datagrams of at least %u bytes", (unsigned)most, (unsigned)carries, (unsigned)room, (unsigned)needs);
    }
    return false;
}

// ...asked of a network a match is about to be on, and said on stderr where it doesn't fit
static bool input_goes(const purr_game *game, const purr_transport *network)
{
    char why[PURR_MESSAGE_BYTES];
    if (purr_session_input_fits(game, network, why, sizeof why)) return true;
    fprintf(stderr, "purr: %s\n", why);
    return false;
}

static void send_packet(const purr_transport *t, const purr_address to, const purr_writer *w, traffic *counted)
{
    assert(!w->overflow); // Every message is sized to fit: one that doesn't would be lost without a word
    // ...and to what its network carries (limit_of): none longer is handed to it, whatever sized it
    assert(w->size <= limit_of(t));
    if (w->overflow || !t->send || w->size > purr_transport_datagram(t)) return;
    t->send(t->self, to, w->data, w->size);
    if (to.kind != PURR_ADDRESS_LOOPBACK) counted->sent += w->size;
}

// A signed number as a varint, its sign in the lowest bit: small ones of
// either sign take a byte.
static void write_signed(purr_writer *w, const int32_t v)
{
    purr_write_varint(w, (uint32_t)v << 1 ^ (v < 0 ? UINT32_MAX : 0u));
}

static int32_t read_signed(purr_reader *r)
{
    const uint32_t u = purr_read_varint(r);
    return (int32_t)(u >> 1 ^ (0u - (u & 1u)));
}

static uint32_t varint_size(uint32_t v)
{
    uint32_t n = 1;
    for (; v >= 0x80u; v >>= 7) n++;
    return n;
}

static void patch_u64(uint8_t *at, const uint64_t v)
{
    for (int i = 0; i < 8; i++) at[i] = (uint8_t)(v >> (8 * i));
}

// A world's hash, between ticks: what changed of it since its last one is
// hashed on the session's threads where the game can share that out, which
// frees this one of most of it. The same hash either way.
static uint64_t hash_of(const purr_game *g, const void *world, const purr_jobs *jobs)
{
    return jobs && g->hash_world_on ? g->hash_world_on(world, jobs) : g->hash_world(world);
}

static uint32_t client_event_causes(const purr_event_log *events, purr_entity *out, const uint32_t capacity)
{
    uint32_t count = 0;
    for (uint32_t at = 0; events && at < events->size;) {
        const purr_heard *heard = (const purr_heard *)(events->bytes + at);
        at += heard->size;
        if (heard->event == PURR_HEARD_DESTROYED_CAUSE) {
            if (out && count < capacity) out[count] = heard->target;
            count++;
        }
    }
    return count;
}

// Whether the game's ticks take messages beside commands: other shards', or
// what its loads of the server's store found (purr/storage.h). They go the
// same way: in the tick's frame or by download, in the journal, in a replay.
static bool takes_messages(const purr_game *g)
{
    return g->shards != NULL || g->stored != NULL;
}

// One such message, for the coming tick of `world`.
static void take_message(const purr_game *g, void *world, const uint8_t *data, const uint32_t size)
{
    if (size && data[0] == PURR_STORED_MESSAGE) {
        if (g->stored) (void)g->stored(world, data, size);
    } else if (g->shards) g->shards->receive(world, data, size);
}

// What was journaled for a player over the ticks a repair replaces, from `base_tick` on: the entities it could see
// that were destroyed, where the game keeps no journal, which has them as records of its own, and the journal, packed.
// Sets CLIENT_ENV_HAS_DIED / CLIENT_ENV_HAS_EVENTS in `flags` only when non-empty.
static void write_repair_events(const purr_game *g, purr_writer *w, uint8_t *flags, const void *world, const void *had,
                                const purr_event_log *events, const purr_player_id player, const uint32_t base_tick)
{
    uint32_t died_count = !g->tick_client_events && had && g->client_destroyed
        ? g->client_destroyed(world, had, player, NULL, 0) : 0;
    if (died_count) {
        purr_entity *died = malloc((size_t)died_count * sizeof *died);
        if (!died) purr_out_of_memory();
        died_count = g->client_destroyed(world, had, player, died, died_count);
        if (died_count) {
            *flags |= CLIENT_ENV_HAS_DIED;
            purr_write_varint(w, died_count);
            for (uint32_t i = 0; i < died_count; i++) {
                purr_write_varint64(w, died[i].birth);
                purr_write_varint64(w, died[i].lineage);
            }
        }
        free(died);
    }
    purr_writer packed = {.grows = true};
    if (events) purr_events_pack(&packed, events, base_tick, g->client_event_same);
    if (packed.overflow) purr_out_of_memory();
    if (packed.size) {
        *flags |= CLIENT_ENV_HAS_EVENTS;
        purr_write_varint(w, packed.size);
        purr_write_bytes(w, packed.data, packed.size);
    }
    free(packed.data);
}

// A journal that came packed, checked to be the game's: false where it isn't one.
static bool read_journal(const purr_game *g, const uint8_t *data, const uint32_t size, const uint32_t tick,
                         purr_event_log *events)
{
    *events = (purr_event_log){0};
    if (!size) return true;
    if (!g->check_client_events) return false;
    uint32_t count = 0;
    uint8_t *bytes = purr_events_unpack(data, size, tick, g->client_event_same, &count);
    if (!bytes) return false;
    if (!g->check_client_events(bytes, count, &events->build, &events->count)) {
        free(bytes);
        *events = (purr_event_log){0};
        return false;
    }
    events->bytes = bytes;
    events->size = events->capacity = count;
    return true;
}

// The entities a journal says were destroyed as the player saw them (to free(), `*count` of them), or NULL
static purr_entity *journal_destroyed(const purr_event_log *events, uint32_t *count)
{
    *count = client_event_causes(events, NULL, 0);
    if (!*count) return NULL;
    purr_entity *died = malloc((size_t)*count * sizeof *died);
    if (!died) purr_out_of_memory();
    client_event_causes(events, died, *count);
    return died;
}

// The world a player may have at a tick it confirmed, as both machines have it: a projection up to its waits
// (purr_game.client_state), as the player's machine can have others of those than it was told
static uint8_t *confirmed_state(const purr_game *g, const void *world, const purr_player_id player, uint32_t *size)
{
    uint8_t *bytes = g->client_state(world, player, size);
    if (!bytes || *size < 4u) return bytes;
    purr_reader last = {bytes, *size, *size - 4u, false};
    const uint32_t waits = purr_read_u32(&last);
    if (waits <= *size - 4u) *size -= 4u + waits;
    return bytes;
}

// Canonical permitted bytes use the existing page/run compressor. The base
// is a verified logical tick, never the receiver's unverified prediction.
static uint8_t *pack_client_state(const purr_game *g, const void *world, const void *base,
                                  const void *had, const purr_event_log *events, const purr_player_id player,
                                  const uint32_t base_tick, const uint32_t to_tick, uint32_t *size,
                                  const uint8_t *needs, uint32_t needs_size, uint64_t *read)
{
    uint32_t count = 0, previous_count = 0;
    uint8_t *bytes = g->client_state(world, player, &count);
    uint8_t *previous = base && !needs ? confirmed_state(g, base, player, &previous_count) : NULL;
    if (read) *read += (uint64_t)count + previous_count; // The projections' bytes read (purr_server.whole_work)
    if (!bytes || (base && !needs && !previous)) {
        free(bytes);
        free(previous);
        return NULL;
    }
    uint32_t packed_size = 0;
    uint8_t *packed = needs ? purr_recipient_patch(bytes, count, needs, needs_size, &packed_size)
        : purr_recipient_delta_pack_raw(bytes, count, previous, previous_count, &packed_size, NULL);
    if (!packed) { free(bytes); free(previous); return NULL; }
    uint8_t flags = (uint8_t)((needs ? 1u : 0u) | (base ? CLIENT_ENV_HAS_BASE : 0u) | CLIENT_ENV_HAS_HASH);
    purr_writer w = {.grows = true};
    purr_write_u8(&w, flags); // Patched once events set HAS_DIED / HAS_EVENTS
    purr_write_u64(&w, purr_hash(bytes, count));
    if (base) purr_write_varint(&w, to_tick - base_tick);
    write_repair_events(g, &w, &flags, world, had, events, player, base ? base_tick : UINT32_MAX);
    w.data[0] = flags;
    purr_write_varint(&w, count);
    purr_write_bytes(&w, packed, packed_size);
    free(packed);
    free(bytes);
    free(previous);
    if (w.overflow) purr_out_of_memory();
    *size = w.size;
    return w.data;
}

// What a player said of its own run of the ticks from the world it confirmed, `from`, to `to`, as it asked for a
// repair (OWN_FOLLOWS)
typedef struct said_run {
    uint32_t from, to;
    uint32_t journals[OWN_TICKS];
    purr_client_sums sums;
} said_run;

// Room for what repairs read, used again. What a repair reads is written once, a few hundred kilobytes at a time, and
// fresh memory comes a page at a time from the system, each page's first write a fault, and goes back to it as it's
// let go of: on a busy server most of a read's time was those faults. The room of
// what was read and packed comes back here, from whichever thread packed it, and the next read writes into it. What
// it holds has no part in what's read or sent: only where the bytes are written.
#define READ_ROOMS 64u                        // Rooms kept at most...
#define READ_ROOM_BYTES (64u * 1024u * 1024u) // ...and bytes of them
typedef struct read_room {
    uint8_t *data[READ_ROOMS];
    uint32_t capacity[READ_ROOMS];
    uint32_t count;
    uint64_t bytes;
    uint32_t lock;
} read_room;

static void read_room_lock(read_room *s)
{
    while (__atomic_exchange_n(&s->lock, 1u, __ATOMIC_ACQUIRE)) purr_yield();
}

static void read_room_unlock(read_room *s)
{
    __atomic_store_n(&s->lock, 0u, __ATOMIC_RELEASE);
}

// An empty writer that grows, in kept room where there is some (NULL `s`: none)
static purr_writer read_room_take(read_room *s)
{
    purr_writer w = {.grows = true};
    if (!s) return w;
    read_room_lock(s);
    if (s->count) { // The last given back, the likeliest to be in a cache still
        s->count--;
        w.data = s->data[s->count];
        w.capacity = s->capacity[s->count];
        s->bytes -= w.capacity;
    }
    read_room_unlock(s);
    return w;
}

// A writer's room back (NULL `s`: let go of), emptied
static void read_room_give(read_room *s, purr_writer *w)
{
    uint8_t *data = w->data;
    const uint32_t capacity = w->capacity;
    *w = (purr_writer){0};
    if (!data) return;
    if (s && capacity) {
        read_room_lock(s);
        const bool kept = s->count < READ_ROOMS && s->bytes + capacity <= READ_ROOM_BYTES;
        if (kept) {
            s->data[s->count] = data;
            s->capacity[s->count] = capacity;
            s->count++;
            s->bytes += capacity;
            data = NULL;
        }
        read_room_unlock(s);
    }
    free(data);
}

static void read_room_free(read_room *s)
{
    for (uint32_t i = 0; i < s->count; i++) free(s->data[i]);
    *s = (read_room){0};
}

// A repair as what changed for the player since the world it confirmed, entity
// by entity (purr_game.client_changes), in pack_client_state's envelope: what
// it costs to make and to send goes by what changed, never by how much the
// player has. `hash` is the projection hash its frame for that tick carries,
// which the patched world has to come to. `mostly_changed`: most of it is
// entities the player already had, another value of each, where comparing the
// player's own run of the tick (the hash offer) may send far less.
//
// It's made in two steps, so that a big one (a whole view arriving) needn't be one update's work: what changed, read
// from the two worlds (client_changes_read), and those bytes packed (client_changes_pack), which reads no world and
// can come an update later (connection.making).
typedef struct repair_made {
    purr_writer env;                // The envelope up to plan/now/apart/packed
    purr_writer plan, now, was, ends; // What was read (purr_game.client_changes) and record boundaries
    uint32_t changed;               // Bytes of `now` that are another value of an entity the player had
    uint32_t groups;                // Of the player's own run, which it's made against; 0 where it isn't
    uint8_t apart[PURR_CLIENT_GROUPS_MOST / 8u]; // ...those of them that came out otherwise
    uint64_t alike;                 // ...and a bit for each of its ticks that journaled the same, whose journals it leaves out
    read_room *rooms;               // Where their room goes once they're packed, or NULL
} repair_made;

static void free_repair_made(repair_made *m)
{
    free(m->env.data);
    read_room_give(m->rooms, &m->plan);
    read_room_give(m->rooms, &m->now);
    read_room_give(m->rooms, &m->was);
    read_room_give(m->rooms, &m->ends);
    memset(m, 0, sizeof *m);
}

static bool client_changes_read(const purr_game *g, const void *world, const void *base, const void *lineage,
                                const purr_event_log *events, const purr_player_id player, const uint32_t base_tick,
                                const uint32_t to_tick, const uint64_t hash, const bool include_hash, const uint8_t rows,
                                const said_run *own, const uint64_t alike, read_room *rooms, repair_made *m)
{
    memset(m, 0, sizeof *m);
    m->rooms = rooms;
    m->plan = read_room_take(rooms);
    m->now = read_room_take(rooms);
    m->was = read_room_take(rooms);
    m->ends = read_room_take(rooms);
    if (own) {
        m->groups = own->sums.count;
        m->alike = alike;
    }
    if (!g->client_changes(world, base, lineage, player, UINT64_C(1) << rows, own ? &own->sums : NULL, m->apart, &m->plan, &m->now, &m->was,
                           &m->changed, &m->ends)) {
        free_repair_made(m);
        return false;
    }
    m->env = (purr_writer){.grows = true};
    uint8_t flags = (uint8_t)((m->groups ? 3u : 2u) | CLIENT_ENV_HAS_BASE
        | (include_hash ? CLIENT_ENV_HAS_HASH : 0u) | (m->groups && m->alike ? CLIENT_ENV_HAS_ALIKE : 0u));
    purr_write_u8(&m->env, flags);
    if (include_hash) purr_write_u64(&m->env, hash);
    purr_write_varint(&m->env, to_tick - base_tick);
    write_repair_events(g, &m->env, &flags, world, base, events, player, base_tick);
    if (m->env.overflow) purr_out_of_memory();
    m->env.data[0] = flags;
    return true;
}

// Whether what was read is mostly other values of entities the player had, if it packs to more than 32 KiB: only
// then can client_changes_pack say `mostly_changed`. Never one made against the player's own run, which has been
// compared with it already
static bool may_be_mostly_changed(const repair_made *m)
{
    return !m->groups && (uint64_t)m->changed * 2u > m->now.size;
}

// The repair's bytes (to free()) from what was read, which is freed; NULL where they can't be made.
static uint8_t *client_changes_pack(repair_made *m, uint32_t *size, bool *mostly_changed)
{
    uint32_t packed_size = 0;
    uint8_t *packed = purr_recipient_records_pack(m->now.data, m->now.size, m->was.data, m->was.size,
                                                  m->ends.data, m->ends.size, &packed_size);
    bool by_records = packed != NULL;
    // The other way too where that took little off, and the smaller is sent. Not always both: this one takes longer, and
    // hardly ever wins otherwise
    if (!by_records || purr_recipient_records_took_little(packed_size, m->now.size)) {
        // (Its index of spans in kept room too: half a megabyte fresh from the system for each, as players' repairs are
        // packed on several threads at once, had them wait on each other for it)
        purr_writer index = read_room_take(m->rooms);
        if (index.capacity < PURR_RECIPIENT_INDEX_BYTES) {
            free(index.data);
            index.data = malloc(PURR_RECIPIENT_INDEX_BYTES);
            if (!index.data) purr_out_of_memory();
            index.capacity = PURR_RECIPIENT_INDEX_BYTES;
        }
        uint32_t spans_size = 0;
        uint8_t *spans = purr_recipient_delta_pack_raw(m->now.data, m->now.size, m->was.data, m->was.size, &spans_size,
                                                       (uint32_t *)(void *)index.data);
        read_room_give(m->rooms, &index);
        if (!spans && !by_records) {
            free_repair_made(m);
            return NULL;
        }
        if (spans && (!by_records || spans_size <= packed_size + 1u)) { // (A byte more: its mode)
            free(packed);
            packed = spans;
            packed_size = spans_size;
            by_records = false;
        } else {
            free(spans);
        }
    }
    *mostly_changed = packed_size > 32u * 1024u && may_be_mostly_changed(m);
    purr_write_varint(&m->env, m->plan.size);
    purr_write_bytes(&m->env, m->plan.data, m->plan.size);
    purr_write_varint(&m->env, m->now.size);
    if (m->groups) {
        purr_write_bytes(&m->env, m->apart, (m->groups + 7u) / 8u);
        if (m->alike) purr_write_varint64(&m->env, m->alike);
    }
    if (by_records) purr_write_u8(&m->env, PURR_RECIPIENT_MODE_RECORDS);
    purr_write_bytes(&m->env, packed, packed_size);
    free(packed);
    if (m->env.overflow) purr_out_of_memory();
    uint8_t *bytes = m->env.data;
    *size = m->env.size;
    m->env = (purr_writer){0}; // Its bytes are the caller's now
    free_repair_made(m);
    return bytes;
}

// This machine's own run of the ticks from the world it confirmed, `from`, on to `to`, kept as it asks for a repair:
// what it says of it (OWN_FOLLOWS), and what the repair is then taken over.
typedef struct own_run {
    bool kept; // It's there
    uint32_t from, to;
    void *world;                       // As it came out
    purr_event_log journals[OWN_TICKS]; // What each tick journaled here for this player, `had` of them known (a bit each)
    uint64_t had;
    bool summed; // It's settled how far it goes, and `sums` is what it came to
    purr_client_sums sums;
    double said; // When it was last said, or a negative
} own_run;

static void drop_own_run(const purr_game *g, own_run *own)
{
    if (own->world) {
        free_world(g, own->world);
        free(own->world);
    }
    for (uint32_t i = 0; i < OWN_TICKS; i++) purr_event_log_free(&own->journals[i]);
    memset(own, 0, sizeof *own);
}

// The journal of the ticks `own` goes over: of those with a bit in `alike` its own, and of the others `came`, which
// becomes it.
static void take_own_journals(purr_event_log *came, const own_run *own, const uint64_t alike)
{
    purr_event_log all = {0};
    uint32_t at = 0;
    for (uint32_t i = 0; i < own->to - own->from; i++) {
        const purr_event_log *mine = &own->journals[i];
        for (uint32_t from = 0; (alike >> i & 1u) && from < mine->size;) {
            const purr_heard *heard = (const purr_heard *)(mine->bytes + from);
            from += heard->size;
            purr_event_log_copy(&all, mine, heard, heard->as);
        }
        while (at < came->size) {
            const purr_heard *heard = (const purr_heard *)(came->bytes + at);
            if (heard->tick > own->from + i) break;
            at += heard->size;
            purr_event_log_copy(&all, came, heard, heard->as);
        }
    }
    purr_event_log_free(came);
    *came = all;
}

// What a byte of a client's view is counted as (purr_budget_take): itself, the same made again to check it, and the
// world it's loaded into
#define CLIENT_STATE_ROOM 4u

// Whether a hash is the one a tick was sent with, which is its upper half (FRAME_HASH_KEPT): every tick's goes twice to
// every player, and four bytes tell a world that came out otherwise as well. One in four billion of those has the same
// half, and is told by the next tick's, which is of the whole world again
static bool same_half(const uint64_t a, const uint64_t b)
{
    return (a ^ b) >> 32 == 0;
}

// `own`: this machine's run of the ticks the repair goes over, where it said what that came to, or NULL.
// `has_frame_hash`/`known_hash`: the authoritative projection hash from frame `to_tick - 1`, if already received.
static bool unpack_client_state(const purr_game *g, void *world, const void *base, const own_run *own,
                                const purr_player_id player, const uint32_t base_tick, const uint32_t to_tick,
                                const bool has_frame_hash, const uint64_t known_hash,
                                const uint8_t *data, const uint32_t size, purr_entity **destroyed,
                                uint32_t *destroyed_count, purr_event_log *events, const void *loaded,
                                const uint8_t *loaded_bytes, uint32_t loaded_size,
                                uint8_t **kept_bytes, uint32_t *kept_size,
                                const uint8_t *candidate, uint32_t candidate_size, bool *by_changes)
{
    *by_changes = false;
    purr_reader in = {data, size, 0, false};
    const uint8_t flags = purr_read_u8(&in);
    if (in.failed || (flags & ~(CLIENT_ENV_CODEC_MASK | CLIENT_ENV_HAS_BASE | CLIENT_ENV_HAS_HASH
                                | CLIENT_ENV_HAS_DIED | CLIENT_ENV_HAS_EVENTS | CLIENT_ENV_HAS_ALIKE))) return false;
    const uint32_t codec = flags & CLIENT_ENV_CODEC_MASK;
    const bool has_base = (flags & CLIENT_ENV_HAS_BASE) != 0;
    const bool has_hash = (flags & CLIENT_ENV_HAS_HASH) != 0;
    if (has_base != (base != NULL)) return false;
    if ((flags & CLIENT_ENV_HAS_ALIKE) && codec != 3u) return false;
    if (!has_hash && ((codec != 2u && codec != 3u) || !has_frame_hash)) return false;
    const uint64_t hash = has_hash ? purr_read_u64(&in) : known_hash;
    if (has_base) {
        const uint32_t span = purr_read_varint(&in);
        if (in.failed || !span || span > to_tick || to_tick - span != base_tick) return false;
    }
    uint32_t died_count = (flags & CLIENT_ENV_HAS_DIED) ? purr_read_varint(&in) : 0u;
    if (in.failed || ((flags & CLIENT_ENV_HAS_DIED) && !died_count)
        || died_count > (in.size - in.at) / 2u
        || (uint64_t)died_count * sizeof(purr_entity) > SIZE_MAX) return false;
    purr_entity *died = died_count ? malloc((size_t)died_count * sizeof *died) : NULL;
    if (died_count && !died) return false;
    for (uint32_t i = 0; i < died_count; i++) {
        died[i].birth = purr_read_varint64(&in);
        died[i].lineage = purr_read_varint64(&in);
    }
    if (in.failed) { free(died); return false; }
    const uint32_t event_size = (flags & CLIENT_ENV_HAS_EVENTS) ? purr_read_varint(&in) : 0u;
    if ((flags & CLIENT_ENV_HAS_EVENTS) && !event_size) { free(died); return false; }
    const uint8_t *event_bytes = purr_read_bytes(&in, event_size);
    purr_event_log journal;
    if (!event_bytes || !read_journal(g, event_bytes, event_size, base ? base_tick : UINT32_MAX, &journal)) {
        free(died);
        return false;
    }
    if (g->tick_client_events && died_count) { // The journal has them, and nothing else says so
        free(died);
        purr_event_log_free(&journal);
        return false;
    }
    uint32_t count = 0;
    uint32_t previous_count = 0;
    uint8_t *previous = base && codec == 0u ? confirmed_state(g, base, player, &previous_count) : NULL;
    uint8_t *bytes = NULL;
    bool ok = !in.failed && (!base || codec == 1u || codec == 2u || codec == 3u || previous);
    bool changes = false;
    if (ok && (codec == 2u || codec == 3u)) {
        // What changed, entity by entity, into a copy of the world it was made from (client_changes_pack), or, made
        // against this machine's own run, into a copy of that with what came out otherwise put back
        const uint32_t plan_size = purr_read_varint(&in);
        const uint8_t *plan = purr_read_bytes(&in, plan_size);
        const uint32_t now_size = purr_read_varint(&in);
        const uint8_t *apart = NULL;
        uint64_t alike = 0;
        if (codec == 3u) {
            const bool mine = own && base && own->summed && own->sums.count && g->client_changes_back;
            apart = mine ? purr_read_bytes(&in, (own->sums.count + 7u) / 8u) : NULL;
            alike = apart && (flags & CLIENT_ENV_HAS_ALIKE) ? purr_read_varint64(&in) : 0u;
            if ((flags & CLIENT_ENV_HAS_ALIKE) && !alike) apart = NULL;
        }
        const uint32_t packed_size = in.failed ? 0u : in.size - in.at;
        const uint8_t *packed = purr_read_bytes(&in, packed_size);
        uint32_t was_size = 0;
        purr_writer was_ends = {.grows = true};
        const bool record_coded = packed && packed_size >= 1u && packed[0] == PURR_RECIPIENT_MODE_RECORDS;
        uint8_t *was = base && plan && packed && !in.failed && g->client_changes_base && g->apply_client_changes
            && (codec == 2u || (apart && !(alike & ~own->had)))
            ? g->client_changes_base(base, player, plan, plan_size, &was_size, record_coded ? &was_ends : NULL) : NULL;
        uint8_t *now = was && purr_budget_take(CLIENT_STATE_ROOM * (uint64_t)now_size) ? calloc(now_size ? now_size : 1u, 1) : NULL;
        ok = now && in.at == size
            && (record_coded
                    ? purr_recipient_records_unpack(now, now_size, was, was_size, was_ends.data, was_ends.size,
                                                    packed + 1u, packed_size - 1u)
                    : purr_recipient_delta_unpack_raw(now, now_size, was, was_size, packed, packed_size));
        free(was_ends.data);
        if (ok) {
            g->copy_world(world, apart ? own->world : base);
            ok = (!apart || g->client_changes_back(world, base, player, apart, own->sums.count))
                && g->apply_client_changes(world, plan, plan_size, now, now_size, was, was_size)
                && (has_hash ? g->client_hash(world, player) == hash : same_half(g->client_hash(world, player), hash));
        }
        if (ok && apart) take_own_journals(&journal, own, alike);
        if (ok && apart && g->client_doubt_waits) g->client_doubt_waits(world, own->world, base, player);
        free(now);
        free(was);
        changes = true;
        *by_changes = true;
    } else if (ok && codec == 1u) {
        count = purr_read_varint(&in);
        const uint32_t packed_size = in.failed ? 0u : in.size - in.at;
        const uint8_t *packed = purr_read_bytes(&in, packed_size);
        uint32_t decoded = 0;
        ok = packed && !in.failed && in.at == size
            && purr_recipient_patch_apply(candidate, candidate_size, packed, packed_size, &bytes, &decoded)
            && decoded == count && purr_budget_take((CLIENT_STATE_ROOM - 1u) * (uint64_t)count);
    } else if (ok && codec == 0u) {
        count = purr_read_varint(&in);
        const uint32_t packed_size = in.failed ? 0u : in.size - in.at;
        const uint8_t *packed = purr_read_bytes(&in, packed_size);
        bytes = packed && !in.failed && purr_budget_take(CLIENT_STATE_ROOM * (uint64_t)count)
            ? calloc(count ? count : 1u, 1) : NULL;
        ok = bytes && in.at == size
            && purr_recipient_delta_unpack_raw(bytes, count, previous, previous_count, packed, packed_size);
    } else ok = false;
    if (!changes) ok = ok && purr_hash(bytes, count) == hash;
    // Loaded, the world says what it was sent: its projection is those bytes again (client_hash is another
    // hash, of its values, which frames check)
    if (ok && !changes) {
        bool reloaded = false;
        if (loaded && g->reload_client_state) {
            g->copy_world(world, loaded);
            reloaded = g->reload_client_state(world, bytes, count, loaded_bytes, loaded_size);
        }
        ok = reloaded || g->load_client_state(world, bytes, count);
    }
    if (ok && !changes) {
        uint32_t again_count = 0;
        uint8_t *again = g->client_state(world, player, &again_count);
        ok = again && purr_hash(again, again_count) == hash;
        free(again);
    }
    if (ok) {
        if (g->tick_client_events) died = journal_destroyed(&journal, &died_count);
        *destroyed = died;
        *destroyed_count = died_count;
        *events = journal;
    } else {
        free(died);
        purr_event_log_free(&journal);
    }
    free(previous);
    if (ok && g->reload_client_state && !changes) {
        *kept_bytes = bytes;
        *kept_size = count;
    } else free(bytes);
    return ok;
}

// What a frame has room for of shard messages
#define SHARD_MESSAGES_ROOM (64u * (SHARD_MESSAGE_HEAD + PURR_COMMAND_BYTES))
_Static_assert(2u * SHARD_BYTES_PER_TICK + SHARD_MESSAGE_HEAD <= SHARD_MESSAGES_ROOM, "a tick just short of its bytes has room for one more");
// The most a frame can take: its hash, the events, which inputs changed and
// were late, and every slot's input, after its size.
static uint32_t frame_capacity(const purr_game *g)
{
    const uint32_t players = purr_game_players(g);
    const uint64_t size = 8u + 1u + 5u + 4ull * EVENTS_PER_PLAYER * players + EVENT_NUMBER_MOST * players
        + 2u * ((players + 7u) / 7u)
        + (players + 1ull) * (5ull + g->max_input_bytes)
        + (g->command ? 5u + PURR_COMMANDS_PER_TICK * (15u + PURR_COMMAND_BYTES) : 0u)
        + (takes_messages(g) ? 5u + SHARD_MESSAGES_ROOM : 0u);
    return size <= UINT32_MAX / 2u ? (uint32_t)size : 0u;
}

// A shard message handed to the server for a coming tick (purr_server_inject):
// up to PURR_COMMAND_BYTES goes in the frame, in a split world up to
// SHARD_BYTES_PER_TICK, and a bigger one is published first, as a big command
// is, under `published`.
typedef struct injected {
    uint8_t *data;
    uint32_t size;
    uint32_t published;
    bool early; // Waits for a later tick (hold_early)...
    uint32_t other; // ...as does this one, the first of another sender's: its index + 1, 0 after the last
} injected;


// How many of them a tick's frame names as downloads, and how many it takes
#define SHARD_DOWNLOADS_PER_TICK 64u
static uint32_t messages_per_tick(const purr_game *g)
{
    return g->shards ? PURR_SHARD_MESSAGES_PER_TICK : PURR_STORED_IN_FRAME;
}

// Whose a published download is when it's a shard message: no player's
#define PUBLISHED_SHARD UINT32_MAX

// A command waiting: at the server, for its turn in a tick; at a client, to
// be sent, until a verified world has it. `sequence` is its channel's, or an
// unordered command's id. One bigger than a datagram goes in chunks:
// `published` is its download's number, once the server gave it one (which
// the client learns when its upload is whole), and `uploaded` whether the
// server has all of it.
typedef struct pending_command {
    uint32_t channel;
    uint32_t sequence;
    uint32_t size;
    uint8_t *data;
    double sent;
    uint32_t published;
    bool uploaded;
} pending_command;

// A player's, in the order they came: PURR_COMMAND_PENDING in each channel
// at most, the unordered ones counted as a channel of their own.
typedef struct command_queue {
    pending_command *items;
    uint32_t count;
    uint32_t capacity;
} command_queue;

static void remove_command(command_queue *q, const uint32_t index)
{
    free(q->items[index].data);
    memmove(q->items + index, q->items + index + 1u, (size_t)(--q->count - index) * sizeof *q->items);
}

static void clear_commands(command_queue *q)
{
    while (q->count) remove_command(q, q->count - 1u);
}

static void free_commands(command_queue *q)
{
    clear_commands(q);
    free(q->items);
    *q = (command_queue){0};
}

static uint32_t channel_count(const command_queue *q, const uint32_t channel)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < q->count; i++) n += q->items[i].channel == channel ? 1u : 0u;
    return n;
}

static bool big_command(const uint32_t size)
{
    return size > PURR_COMMAND_BYTES;
}

// Whether a shard message goes in its tick's frame. Without shards they're the store's answers, as commands are
static bool message_in_frame(const purr_game *g, const uint32_t size)
{
    return !big_command(size) || (g->shards && size <= SHARD_BYTES_PER_TICK);
}

// A frame's shard message of `size` bytes: them, or where they're a download's its `number` (none is 0, which a big one
// that's in the frame says)
static const uint8_t *read_message(purr_reader *r, const uint32_t size, uint32_t *number)
{
    *number = big_command(size) ? purr_read_varint(r) : 0u;
    return *number ? NULL : purr_read_bytes(r, size);
}

// Takes `data` (to free()) as the queue's, in its channel, which has room
// for it; else frees it.
static bool append_owned(command_queue *q, const uint32_t channel, const uint32_t sequence, uint8_t *data,
                         const uint32_t size)
{
    if (!data || !size || size > PURR_COMMAND_LIMIT || channel_count(q, channel) >= PURR_COMMAND_PENDING) {
        free(data);
        return false;
    }
    if (q->count == q->capacity) {
        const uint32_t capacity = q->capacity ? 2u * q->capacity : 8u;
        pending_command *items = realloc(q->items, (size_t)capacity * sizeof *items);
        if (!items) {
            free(data);
            return false;
        }
        q->items = items;
        q->capacity = capacity;
    }
    q->items[q->count++] = (pending_command){channel, sequence, size, data, 0, 0, false};
    return true;
}

static bool append_command(command_queue *q, const uint32_t channel, const uint32_t sequence, const uint8_t *data,
                           const uint32_t size)
{
    if (!data || !size || size > PURR_COMMAND_LIMIT) return false;
    uint8_t *copy = malloc(size);
    if (!copy) return false;
    memcpy(copy, data, size);
    return append_owned(q, channel, sequence, copy, size);
}

// Whether a command of `sequence` can still come in `channel` of a world
// where `previous` is the last: unordered ones can at any time, and an
// ordered one's sequence is within a queue's worth after the last.
static bool sequence_pending(const uint32_t channel, const uint32_t sequence, const uint32_t previous)
{
    if (channel == PURR_COMMAND_UNORDERED) return true;
    return sequence > previous && sequence - previous <= PURR_COMMAND_PENDING;
}

static bool queued(const command_queue *q, const uint32_t channel, const uint32_t sequence)
{
    for (uint32_t i = 0; i < q->count; i++) {
        if (q->items[i].channel == channel && q->items[i].sequence == sequence) return true;
    }
    return false;
}

// Whether a world applied `sequence` in `channel` for `player`: an ordered
// one's sequence is behind the channel's, and an unordered one's id is in
// the window the world keeps.
static bool command_done(const purr_game *g, const void *world, const purr_player_id player, const uint32_t channel,
                         const uint32_t sequence)
{
    if (channel == PURR_COMMAND_UNORDERED) return g->command_applied && g->command_applied(world, player, sequence);
    return sequence <= g->command_sequence(world, player, channel);
}

// Chunks of a big command: as a world's, `part` bytes each (a connection's)
static uint32_t chunks_of(const uint32_t size, const uint32_t part)
{
    return size / part + (size % part != 0u);
}

// The most bytes of a command that goes up whole in a datagram (COMMAND) on a connection whose datagrams are
// `limit` at most: PURR_COMMAND_BYTES where that fits, as on a network that says no limit. A longer one goes up
// in chunks (UPLOAD) and is then the player's queued command as any other: whether its bytes are in its tick's
// frame or come down apart goes by big_command alone, whatever carried it up, so a tick, a journal and a recording
// are the same on every network.
static uint32_t command_whole(const uint32_t limit)
{
    return limit - COMMAND_ROOM < PURR_COMMAND_BYTES ? limit - COMMAND_ROOM : PURR_COMMAND_BYTES;
}

// A transfer's bitmap of chunks: which it has from the first (`ack`), and of
// the 64 after those, as the CLIENT and SERVER say them
static void chunks_had(const uint8_t *have, const uint32_t count, uint32_t *ack, uint64_t *mask)
{
    *ack = 0;
    *mask = 0;
    while (*ack < count && have[*ack]) (*ack)++;
    for (uint32_t i = 0; i < 64u && *ack + 1u + i < count; i++) {
        if (have[*ack + 1u + i]) *mask |= (uint64_t)1 << i;
    }
}

// A set of players (and the server's slot after them) as a varint of as many
// bits as it has: 7 a byte, lowest first, each byte saying whether more come.
// So a set of the first 7 takes a byte, as a 32-bit varint does.
static void write_players(purr_writer *w, const purr_player_set *set)
{
    uint32_t top = set->words ? (set->words - 1u) * 64u : 0u;
    if (set->words) {
        uint64_t last = set->bits[set->words - 1u];
        while (last >>= 1u) top++;
    }
    const uint32_t groups = top / 7u + 1u;
    uint8_t bytes[PLAYER_SET_BYTES];
    for (uint32_t g = 0; g < groups; g++) {
        const uint32_t word = g * 7u >> 6, off = g * 7u & 63u;
        uint64_t part = word < set->words ? set->bits[word] >> off : 0u;
        if (off > 57u && word + 1u < set->words) part |= set->bits[word + 1u] << (64u - off);
        bytes[g] = (uint8_t)((part & 0x7Fu) | (g + 1u < groups ? 0x80u : 0u));
    }
    purr_write_bytes(w, bytes, groups);
}

// Reading stops after as many bytes as a set takes, whatever the last says,
// so bad input can't run on; bits past the set fall off.
static purr_player_set read_players(purr_reader *r)
{
    purr_player_set set = {0};
    const uint32_t most = sizeof set.bits / sizeof *set.bits;
    for (uint32_t g = 0; g < PLAYER_SET_BYTES; g++) {
        const uint8_t byte = purr_read_u8(r);
        const uint32_t word = g * 7u >> 6, off = g * 7u & 63u;
        const uint64_t part = byte & 0x7Fu;
        if (word < most) set.bits[word] |= part << off;
        if (off > 57u && word + 1u < most) set.bits[word + 1u] |= part >> (64u - off);
        set.words = word + 2u < most ? word + 2u : most;
        if (!(byte & 0x80u)) break;
    }
    while (set.words && !set.bits[set.words - 1u]) set.words--;
    return set;
}

enum { CHANGE_BYTES = 1 + 5 + 4 }; // Which, whose and its tick
static uint32_t changes_most(const uint32_t players)
{
    return (CHANGES_PER_PLAYER + EVENTS_PER_PLAYER + 1u) * players; // Those that ran, that wait and that are to come
}

// The most a handover record takes (see send_handover): its server's player,
// whether it's open, the room's code and key, who's in the match and a digest
// each, who's banned, with a digest and a message each, who left it, with a digest each, and the joins and leaves an
// earlier world may not have.
static uint32_t handover_capacity(const uint32_t players)
{
    return 16u + PURR_ROOM_CODE_LENGTH + PURR_ROOM_KEY_LENGTH + 2u * ((players + 7u) / 7u) + 8u * players
         + (8u + PURR_MESSAGE_BYTES) * players
         + (players + 7u) / 7u + 8u * players
         + 5u + CHANGE_BYTES * changes_most(players)
         + 32u + (players + 7u) / 7u + 32u * players; // Match salt, bound slots and account tags
}

static bool players_beyond(const purr_player_set *a, const purr_player_set *b)
{
    uint64_t more = 0;
    for (uint32_t w = 0; w < a->words; w++) more |= a->bits[w] & ~b->bits[w];
    return more != 0;
}

static bool players_meet(const purr_player_set *a, const purr_player_set *b)
{
    uint64_t both = 0;
    for (uint32_t w = 0; w < a->words && w < b->words; w++) both |= a->bits[w] & b->bits[w];
    return both != 0;
}

// Room for four inputs and one packed, whole or as a delta (write_input_delta).
static size_t scratch_size(const purr_game *g)
{
    return 4u * (size_t)g->input_size + g->max_input_bytes + 1u; // (Where each input is, one can be read as the game's)
}

// An input from outside, as every machine will read it: unpacked, packed again
// the one way it packs, and unpacked from that. Returns the packed size, or 0.
static uint32_t canonical_input(const purr_game *g, const uint8_t *data, const uint32_t size, void *input,
                                uint8_t *packed)
{
    if (!g->read_input(data, size, input)) return 0;
    const uint32_t n = g->write_input(input, packed, g->max_input_bytes);
    if (n == 0 || !g->read_input(packed, n, input)) return 0;
    return n;
}

// What's left in the world of the input a tick had, once the next is given none (purr_game.spend_input), packed: an input
// equal to it needn't be given, or sent. 0 for a game where every input after this one must be. `input` is changed.
static uint32_t spent_input(const purr_game *g, void *input, uint8_t *packed)
{
    return g->spend_input(input) ? g->write_input(input, packed, g->max_input_bytes) : 0u;
}

// ---------------------------------------------------------------------------
// Server

#define STORED_FRAME_INLINE 24u // Fits an idle projected frame (9B) or small delta without heap allocation
#define STORED_FRAME_KEPT 1024u // Room a place in the history keeps for its later frames, however small the next one is

typedef struct stored_frame {
    uint32_t tick;
    uint32_t size;
    uint32_t capacity;
    uint8_t *data;
    uint8_t inline_data[STORED_FRAME_INLINE];
    void *world; // With visibility: the full authoritative world before this tick.
    purr_event_log events; // Recipient's authoritative lifecycle journal, also retained for chunked repair.
} stored_frame;

static inline const uint8_t *stored_frame_bytes(const stored_frame *f)
{
    if (!f->size) return NULL;
    return f->size <= STORED_FRAME_INLINE ? f->inline_data : f->data;
}

static bool stored_frame_write(stored_frame *f, const void *src, const uint32_t size)
{
    // Every player has a place for every tick kept: one burst of big frames would hold all their room until the match ends
    if (f->capacity > STORED_FRAME_KEPT && size < f->capacity / 4u) {
        free(f->data);
        f->data = NULL;
        f->capacity = 0;
    }
    if (size <= STORED_FRAME_INLINE) {
        if (size) memcpy(f->inline_data, src, size);
        f->size = size;
        return true;
    }
    if (size > f->capacity) {
        uint32_t cap = f->capacity ? f->capacity : 64u;
        while (cap < size) cap = cap > UINT32_MAX / 2u ? size : cap * 2u;
        uint8_t *buf = realloc(f->data, cap);
        if (!buf) return false;
        f->data = buf;
        f->capacity = cap;
    }
    memcpy(f->data, src, size);
    f->size = size;
    return true;
}

// Every player's inputs for a tick's frames, worked out once: each slot's
// before and after the tick, what a slot withheld reads, which slots each
// recipient may have before and after, and each changed slot's delta
typedef struct frame_inputs {
    uint32_t slots;
    const uint8_t *before;   // slots * input_size (borrowed from given_inputs.had)
    uint8_t *after;          // slots * input_size + 2 * input_size (none, spent)
    size_t after_cap;
    uint8_t *none;           // input_size
    uint8_t *spent;          // input_size: scratch for input_stays and round-trip checks
    uint8_t *allowed_before, *allowed_after; // per recipient, slots each
    size_t allowed_cap;
    uint8_t *changed;        // per slot
    uint32_t *changed_slots; // indices of changed slots in ascending order
    uint32_t slots_cap;
    uint32_t changed_count;
    purr_player_set changed_mask;
    uint32_t packed_bits_total;
    bool none_stays;         // Whether `none` stays `none` in a tick given no input
    bool masks_same;         // Whether allowed_before == allowed_after for all recipients and slots
    bool all_empty;          // No input changed for any recipient
    bool all_full;           // Every recipient gets every changed slot verbatim (packed_bits)
    uint32_t *packed_at, *packed_size; // per slot, into packed (bits when packed_bits, bytes otherwise)
    purr_writer packed;
} frame_inputs;

typedef struct sent_mark {
    uint32_t tick;
    double at;     // When it last went whole; 0 while only its first pieces have
    uint32_t next; // Continue a frame larger than the per-update packet allowance.
    uint16_t said; // The time its last datagram said (millis16): a CLIENT that echoes that or later was sent it by then
    uint8_t sends; // Times it went whole, 255 at most
    bool lost;     // It was shown lost: what that says of the next ticks' copies it says once (connection.frame_copies)
} sent_mark;

// How many SERVERs a player had been sent by the end of the update that said `said`,
// plus the state that update carried so a CLIENT echoing it can omit repeated fields.
typedef struct said_mark {
    uint16_t said;
    bool used;
    bool echo_ok;
    bool has_newest;
    bool has_waited;
    uint32_t sent;
    uint32_t tick;
    uint32_t newest_input;
    uint32_t upload_done;
    uint32_t upload_pub;
    int32_t waited;
} said_mark;

// A tick's whole world, packed to send: every player who joined in that tick
// is sent these bytes, and they go with the last of them.
typedef struct shared_pack {
    uint32_t tick;
    uint8_t *bytes;
    uint32_t size;
    uint32_t refs; // Players being sent it
} shared_pack;

typedef struct connection {
    uint8_t asset_pack[32];
    bool used;
    uint32_t transport;
    purr_address address;
    uint32_t nonce;
    bool local; // On the server's machine: its input is the server's too
    double last_heard;
    uint16_t their_time;
    double their_arrived; // When the datagram that said so arrived, by its transport's clock
    uint32_t rtt_ms;
    uint16_t rtt_echo;
    bool far_reliable; // Its own connection brings everything, its last CLIENT said (HEADER_RELIABLE_BIT)...
    bool reliable;     // ...and so does this server's to it (purr_transport.reliable): what it's sent goes once
    uint32_t handover_gone; // The HANDOVER it was last sent, and when
    double handover_at;
    uint32_t limit; // The longest datagram it's sent: the lesser of what its network (its HELLO) and this server's carry
    uint32_t part;  // ...and the bytes of a part of what goes in several: limit - PART_ROOM
    // It wrote back after its hello, so it is where it said: only then does it
    // join the match and get the world. A hello alone could come from anyone,
    // saying it's anywhere: answering it with the world would send megabytes
    // wherever it said, and put a player in the match who isn't there.
    bool greeted;
    bool new_player; // A new reservation goes away if it never writes back
    bool welcoming;  // It said hello and hasn't written back yet: welcomed every update until it does
    uint32_t *hears; // The types of packets it hears, PURR_PACKET_TYPES at most: NULL until it says some
    uint32_t hear_count;
    double hears_until;    // ...which it says again and again
    purr_packet_credit packets; // What the server passes on of its own
    uint64_t packet_had; // The last packet that named it, of the server's packets_named
    share_stream share; // The tools' messages with it (purr_session_share)

    // The world it's being sent
    bool sending;
    bool has_world; // It has a world to build it from: it's sent the hashes first
    bool can_start; // ...or can start the match itself to have one
    uint32_t snapshot_tick;
    uint32_t view_start; // First authenticated tick of this connection attempt; repairs do not move it.
    uint32_t view_limit; // Latest authoritative tick advertised to this connection.
    uint32_t snapshot_number; // Each thing sent has the next number, from 1
    uint8_t snapshot_kind;    // SEND_WORLD or SEND_HASHES
    bool snapshot_stream;
    uint32_t snapshot_size;
    uint32_t chunk_count;
    uint8_t *snapshot;
    struct shared_pack *shared; // ...is this pack's, a tick's whole world, which other players who joined in that tick are sent too
    void *hashed; // While the hashes are sent: the world they're of, to send once it says what it lacks
    void *repair_base; // Pinned acknowledged endpoint across recipient hash/patch negotiation.
    uint32_t repair_base_tick;
    purr_event_log repair_events;
    double *chunk_sent;
    uint8_t *chunk_fast; // One selective-acknowledgement retry per chunk before its timeout.
    // A projected transfer under SPARE_LEAST chunks, which has no spares: the datagrams each chunk has gone in, and
    // the bytes its chunks' further copies may still take (send_chunks), FRAME_COPIES_ROOM more each tick...
    uint8_t *chunk_copies;
    uint32_t copy_room, copy_tick;
    // ...and how many datagrams such a chunk goes in for this player, by the chunks shown lost in every one they
    // went in (chunk_copies_for); `copies_raised`: by one of what's being sent, which says so once
    uint8_t copies_most;
    bool copies_raised;
    uint32_t chunk_ack;  // It has every chunk before this one
    uint8_t *chunk_had;  // ...and these after it, as its CLIENTs said (a byte each)
    uint32_t chunk_top;  // ...the last of them, plus one
    uint32_t chunks_gone; // Chunks sent at least once
    uint32_t spare_group, spares_gone; // Its spare chunks: how many chunks to one (0: none), and the blocks whose spares went

    // Ticks
    uint32_t frame_ack;  // It has every tick before this one
    uint64_t frame_mask; // ...and these from it on: FRAMES_SAID of them, a second of ticks at 60 a second
    sent_mark *frame_sent;
    // The newest of the server's times its CLIENTs echoed: it had read a
    // datagram sent then when it said which ticks it has. And the last time
    // the server said to it, which no echo can be past.
    uint16_t heard_said, said;
    bool heard_any, said_any;
    // Datagrams in a row each tick goes in (send_frames, servers_read): what
    // the share of SERVERs it didn't read takes, and one more from a tick its
    // acknowledgements show lost in all of them until that's measured again
    uint8_t frame_copies;
    // The SERVERs it was sent, and by which update (said_mark); how many of
    // them it had read as of its newest CLIENT, and how many it had been sent
    // by the update that CLIENT echoes; and of the ones sent since the
    // measuring began (loss_sent), those it didn't read (loss_lost), of which
    // the last CLIENT's (loss_fresh) may be ones that came out of order. The
    // same of the last LOSS_SOON or fewer (soon_sent, soon_lost).
    uint32_t servers_sent;
    said_mark *said_marks;
    uint32_t said_next;
    bool loss_known;
    bool loss_counted; // LOSS_SERVERS of them have been counted once: its copies are what its loss takes, not a start's
    uint8_t loss_read;
    uint32_t loss_at, loss_sent, loss_lost, loss_fresh, soon_sent, soon_lost;
    stored_frame *client_frames; // Recipient-specific frames; NULL without projections.
    void *verified_world; // Last acknowledged full server endpoint, retained for recovery causes.
    uint32_t verified_tick;
    // That endpoint is the server's kept world of verified_tick (a tick before the server's, whose kept world nothing
    // changes), not yet copied into verified_world: it's copied there only as the ring of kept ticks lets it go
    // (keep_verified). Players confirm a tick every tick or two, each a copy of the world that was hardly ever read.
    bool verified_kept;
    uint8_t repair_rows; // How many entities it last said it has, as it asked for a repair: a power of two
    uint32_t repair_requested;
    uint32_t repair_burst;
    double repair_last;
    double repair_stream_until;
    // Ticks between a stream's repairs (0 or 1: every one it asks for), and
    // the endpoint of the last it was sent. A stream that has to start again
    // as soon as the last ended repairs less often than that one (repair_gap_after).
    uint32_t repair_gap;
    uint32_t repair_streamed;
    uint32_t repair_pending; // Accepted request, packed after this update's authoritative ticks.
    said_run *said_run;      // What it last said of its own run, or NULL
    bool repair_pending_own; // ...which the repair it waits for is against
    // A big repair read from the worlds in the last update, to be packed and sent in this one (REPAIR_HEAVY)
    struct repair_making *making;
    // The last world (by its tick) whose check found entities come into this player's sight (purr_game.client_came):
    // a repair asked for of a tick before it is sent as the world is now (repair_as_it_is_now)
    uint32_t came_at;
    bool repair_pending_stream;
    bool journals_whole; // Its ticks' journals go whole, as its newest CLIENT says (CLIENT_JOURNALS)
    // A whole projection it's to be sent, which waits for an update with allowance left for it (want_whole,
    // prepare_wanted): which (WHOLE_NONE: none), since when among those waiting (the order they're prepared in), the
    // tick a repair by the hash offer is to, and what it said its world lacks of the hashes it was offered, with the
    // transfer it said so of
    uint8_t whole_wanted;
    uint64_t whole_asked;
    uint32_t whole_tick;
    uint8_t *whole_lacks;
    uint32_t whole_lacks_size, whole_lacks_number;
    // What it's being sent is its world again (start_snapshot_on), which it may not have asked for; the transfer a
    // WELCOME last named to it and when; and whether a CLIENT of its echoed that time or a later one, so was sent
    // knowing of the transfer (see on_client, where a CLIENT that wants nothing stops one)
    bool sending_world, welcome_heard;
    bool sending_rewind; // The server replaced even a tick a client may have confirmed
    bool sending_edit;   // ...with a debugger's edit in it (purr_session_edit)
    bool hears_confirmed; // Handlers on its machine wait for confirmation, its last CLIENT said (HEADER_CONFIRMED_BIT)
    // What those have yet to hear (skipped_events.h): the events from the tick
    // `events_from` on, the first it hasn't said it has, or that of its first world. `skipped`: those a match that
    // hides state journaled for it; in any other they're the same for every player (purr_server.skipped).
    uint32_t events_from;
    skipped_events skipped;
    uint8_t *front; // ...which go in front of the world it's about to be sent, packed
    uint32_t front_size;
    bool snapshot_events; // ...and do, in the one it's being sent (WELCOME_EVENTS)
    uint32_t welcomed_number;
    uint16_t welcomed_said;
    // It was sent the world and needs every tick from it on, however long
    // that took: the server keeps them until it catches up (keep_needed)
    bool catching_up;

    // Its inputs, by tick
    uint32_t newest_input; // The last tick it has an input for, plus one
    // The last tick it sent an input for, plus one, one that came too late
    // among them: how late it is goes by this. None before its first, as a
    // player who's still being sent the world has no tick to sample one for.
    uint32_t newest_sent;
    uint32_t heard_from; // The tick that was next as it was heard again after it had gone quiet
    bool sent_input;
    uint32_t *input_tick;
    uint16_t *input_size;
    double *input_arrived; // When each first arrived, by its transport's clock
    // The least its inputs waited for the ticks of the last update that ran
    // any (note_wait), in WAITS, and which update that was: nothing known
    // before its first input
    int32_t waited;
    bool waited_known;
    int32_t waited_acked;
    bool waited_acked_valid;
    uint64_t waited_update;
    uint8_t *inputs; // `inputs` of max_input_bytes, then the last one set
    uint32_t last_size;
    command_queue commands;
    // A big command on its way up, one at a time: the upload's number (0:
    // none), the command's sequence and size, its chunks and the bytes so
    // far. `upload_done` is the last upload that came whole, and which
    // command it was: the player is told so, with the number of its download
    // once it's published, until its next upload.
    uint32_t upload_number;
    uint32_t upload_sequence;
    uint32_t upload_size;
    uint32_t upload_chunks;
    uint32_t upload_had;
    uint8_t *upload;
    uint8_t *upload_have;
    uint32_t upload_done;
    uint32_t upload_done_channel;
    uint32_t upload_done_sequence;
    uint32_t upload_done_acked;
    uint32_t upload_done_acked_pub;
    // A big command on its way down, one at a time and in the order of their
    // numbers (published.number, next_download): what the player said it has
    // of it (as of a world's chunks), and when each chunk was sent.
    uint32_t download_number;
    uint32_t download_ack;
    uint64_t download_mask;
    double *download_sent;
    // The last SERVER it was sent: when, the player's time it echoed, and what it said after its times
    // (server_said_nothing_new)
    double server_sent_at;
    uint32_t early_told; // How many of the inputs that came early (purr_server.early_count) it was told or passed over...
    uint32_t early_tick, early_in_tick; // ...and how many of them since the server's last tick
    uint32_t early_row, early_masked; // Its row of purr_server.early_allowed, and of which of those: another is somebody else's
    struct early_sent *early_sent; // Whose, of the next ticks, and the last ticks without them. NULL before the first
    bool early_twice; // Those go in one datagram more than ticks do (copies_for)
    uint16_t server_echoed;
    uint8_t server_said[SERVER_SAID_MOST];
    uint8_t server_said_size;
    uint8_t server_said_flags;
} connection;

// A big command the server took from a player, kept while it goes to every
// player and, once it's in a tick, for as long as the tick's frame is: a
// player sent a world from before it gets it with the ticks it lacks.
typedef struct published {
    uint32_t number;   // Its download's, from 1
    uint32_t player;   // Whose it is
    uint32_t channel;  // ...and its channel, and its sequence in it
    uint32_t sequence;
    uint32_t size;
    uint8_t *data;
    bool dispatched;   // In a tick already...
    uint32_t tick;     // ...this one
    purr_player_set acked; // The players who have all of it
    // Nobody can need it any more, and a player it was on its way to gets the
    // rest of it before it's forgotten (forget_published): nobody else is sent it
    bool dead;
    // Where the match hides state: the players it goes to, those who saw what it's about as it came (command_runs).
    // One who sees it only since is told what it did
    bool chosen;
    purr_player_set who;
    double at; // When it was published
} published;

// splitmix64
static uint64_t next_random(uint64_t *state)
{
    uint64_t z = (*state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// A player the server sent away, and why. A goodbye can be lost, so it tells
// them again whenever they're in touch: when they send from where they were,
// and when they join again with their cookie, from anywhere, as they do to
// take a match over. They're let in again once they come back knowing.
typedef struct kicked {
    bool used;
    uint64_t cookie;      // The player's, if it had one by then
    uint32_t transport;   // Where it was last
    purr_address address;
    uint32_t nonce;       // Its HELLOs, if it was still joining; another one is a new try
    bool banned;          // Told it's banned (purr_server_ban), not kicked
    char message[PURR_MESSAGE_BYTES];
} kicked;

// A kick's message into `out`: as much as fits, cut where a character starts,
// and only while it's UTF-8 (it may come from another machine), stopping at a
// NUL or `size` bytes.
static void copy_message(char out[PURR_MESSAGE_BYTES], const char *message, const size_t size)
{
    size_t n = 0;
    while (message && n < size && message[n]) {
        const unsigned char lead = (unsigned char)message[n];
        const size_t length = lead < 0x80u ? 1u : lead >= 0xC2u && lead < 0xE0u ? 2u : lead >= 0xE0u && lead < 0xF0u ? 3u
                            : lead >= 0xF0u && lead < 0xF5u ? 4u : 0u;
        bool whole = length > 0 && n + length <= size && n + length < PURR_MESSAGE_BYTES;
        for (size_t i = 1; whole && i < length; i++) whole = ((unsigned char)message[n + i] & 0xC0u) == 0x80u;
        if (!whole) break;
        n += length;
    }
    if (n) memcpy(out, message, n);
    memset(out + n, 0, PURR_MESSAGE_BYTES - n);
}

// What a simulation is made of (purr/simulation_parts.h): read, written into a refusal, and made into its sentence.
typedef struct parts_view {
    const uint8_t *version;
    uint32_t version_size;
    const uint8_t *purr;
    bool other_layout; // ...and after it a layout this build doesn't read
    bool rest;         // The layout's parts between builds of one protocol follow
    const uint8_t *code, *assets, *c, *symbols;
    uint32_t packages, symbol_count;
    bool packages_cut, symbols_cut;
    const uint8_t *package, *symbol;
} parts_view;

// The digests after purr's: the code's, its assets', the C's and the symbols'
#define PARTS_DIGESTS 4u

// `size` bytes of parts, false where they aren't (less than the fixed part, a list running past the end). Another
// build's are read as far as this one knows how: its version and purr's digest are where they are in every layout.
static bool parts_read(const uint8_t *data, const uint32_t size, parts_view *v)
{
    *v = (parts_view){0};
    if (!data || size < 2u) return false;
    const uint32_t n = data[1];
    if (n > PURR_PARTS_VERSION_MOST || size - 2u < n + PURR_PARTS_DIGEST) return false;
    v->version = data + 2;
    v->version_size = n;
    v->purr = data + 2u + n;
    uint32_t at = 2u + n + PURR_PARTS_DIGEST;
    if (data[0] != PURR_PARTS_LAYOUT) {
        v->other_layout = true;
        return true;
    }
    if (size == at) return true; // The fixed part alone: the answer to a HELLO of another protocol
    if (size - at < PARTS_DIGESTS * PURR_PARTS_DIGEST + 1u) return false;
    v->code = data + at;
    v->assets = v->code + PURR_PARTS_DIGEST;
    v->c = v->assets + PURR_PARTS_DIGEST;
    v->symbols = v->c + PURR_PARTS_DIGEST;
    at += PARTS_DIGESTS * PURR_PARTS_DIGEST;
    v->packages = data[at] & ~PURR_PARTS_CUT;
    v->packages_cut = (data[at] & PURR_PARTS_CUT) != 0;
    at++;
    if (size - at < 2u * v->packages + 1u) return false;
    v->package = data + at;
    at += 2u * v->packages;
    v->symbol_count = data[at] & ~PURR_PARTS_CUT;
    v->symbols_cut = (data[at] & PURR_PARTS_CUT) != 0;
    at++;
    if (size - at < PURR_PARTS_SYMBOL * v->symbol_count) return false;
    v->symbol = data + at;
    v->rest = true;
    return true;
}

// A build's own parts, which purrc wrote whole: read by their own lengths
static bool own_parts(const purr_game *game, parts_view *v)
{
    return game && game->simulation_parts && parts_read(game->simulation_parts, UINT32_MAX, v);
}

uint32_t purr_simulation_parts_write(const purr_game *game, uint8_t *out, const uint32_t room, const bool fixed_only)
{
    parts_view own;
    if (!out || !own_parts(game, &own)) return 0;
    const uint32_t fixed = 2u + own.version_size + PURR_PARTS_DIGEST;
    if (room < fixed) return 0;
    memcpy(out, game->simulation_parts, fixed);
    if (fixed_only || own.other_layout || !own.rest || room - fixed < PARTS_DIGESTS * PURR_PARTS_DIGEST + 2u) return fixed;
    uint32_t at = fixed;
    memcpy(out + at, own.code, PARTS_DIGESTS * PURR_PARTS_DIGEST);
    at += PARTS_DIGESTS * PURR_PARTS_DIGEST;
    uint32_t left = room - at - 2u; // The two lists' counts
    const uint32_t packages = own.packages * 2u <= left ? own.packages : left / 2u;
    left -= packages * 2u;
    const uint32_t symbols = own.symbol_count * PURR_PARTS_SYMBOL <= left ? own.symbol_count : left / PURR_PARTS_SYMBOL;
    out[at++] = (uint8_t)(packages | (packages < own.packages || own.packages_cut ? PURR_PARTS_CUT : 0u));
    memcpy(out + at, own.package, packages * 2u);
    at += packages * 2u;
    out[at++] = (uint8_t)(symbols | (symbols < own.symbol_count || own.symbols_cut ? PURR_PARTS_CUT : 0u));
    memcpy(out + at, own.symbol, symbols * PURR_PARTS_SYMBOL);
    return at + symbols * PURR_PARTS_SYMBOL;
}

// The sentence as it's made, cut at PURR_MESSAGE_BYTES - 1
typedef struct sentence {
    char *out;
    uint32_t at;
} sentence;

static void say_text(sentence *s, const char *text, const size_t n)
{
    for (size_t i = 0; i < n && s->at < PURR_MESSAGE_BYTES - 1u; i++) {
        const unsigned char ch = (unsigned char)text[i];
        s->out[s->at++] = ch >= ' ' && ch < 0x7Fu ? (char)ch : '?'; // Another machine's text says only what it may
    }
    s->out[s->at] = '\0';
}

static void say(sentence *s, const char *text) { say_text(s, text, strlen(text)); }

static void say_number(sentence *s, const uint32_t n)
{
    char text[16];
    snprintf(text, sizeof text, "%u", n);
    say(s, text);
}

// This build's name of the `index`th of its packages and then symbols (purr_game.simulation_names)
static const char *own_name(const purr_game *game, uint32_t index)
{
    const char *at = game->simulation_names;
    if (!at) return "";
    while (index--) at += strlen(at) + 1u;
    return at;
}

// How a symbol of this build stands on the host: its entry there, or none
static const uint8_t *host_symbol(const parts_view *host, const uint8_t *ours)
{
    for (uint32_t j = 0; j < host->symbol_count; j++) {
        const uint8_t *theirs = host->symbol + j * PURR_PARTS_SYMBOL;
        if (theirs[0] == ours[0] && theirs[1] == ours[1]) return theirs;
    }
    return NULL;
}

// Whether a symbol of this build stands otherwise on the host, as far as the host's list says: one it left out of a
// cut list isn't known. A symbol neither defines nor reads isn't in a list: not defined there.
static bool symbol_differs(const parts_view *host, const uint8_t *ours, const uint8_t **theirs)
{
    *theirs = host_symbol(host, ours);
    if (*theirs) return memcmp(*theirs + 2, ours + 2, 2) != 0;
    return !host->symbols_cut && (ours[4] & PURR_PART_DEFINED);
}

// The host's symbols this build has no entry for, defined there, with `flag`: named by none of this build's
static uint32_t host_only_symbols(const parts_view *host, const parts_view *ours, const uint8_t flag)
{
    uint32_t n = 0;
    for (uint32_t j = 0; j < host->symbol_count; j++) {
        const uint8_t *theirs = host->symbol + j * PURR_PARTS_SYMBOL;
        bool known = false;
        for (uint32_t i = 0; i < ours->symbol_count && !known; i++) {
            const uint8_t *mine = ours->symbol + i * PURR_PARTS_SYMBOL;
            known = mine[0] == theirs[0] && mine[1] == theirs[1];
        }
        n += !known && (theirs[4] & PURR_PART_DEFINED) && (theirs[4] & flag);
    }
    return n;
}

// A symbol the game's code reads that the two builds have otherwise: the sentence, or false for none
static bool say_read_symbol(sentence *s, const purr_game *game, const parts_view *ours, const parts_view *host)
{
    for (uint32_t i = 0; i < ours->symbol_count; i++) {
        const uint8_t *mine = ours->symbol + i * PURR_PARTS_SYMBOL, *theirs;
        if (!symbol_differs(host, mine, &theirs) || !((mine[4] | (theirs ? theirs[4] : 0u)) & PURR_PART_READ)) continue;
        const char *name = own_name(game, ours->packages + i);
        const bool here = (mine[4] & PURR_PART_DEFINED) != 0, there = theirs && (theirs[4] & PURR_PART_DEFINED);
        const bool debug = strcmp(name, "DEBUG") == 0;
        if (strcmp(name, PURR_PART_DEVELOPMENT) == 0 && here != there) {
            say(s, here ? "Different simulation: this machine runs a development build and the host a release build"
                   : "Different simulation: the host runs a development build and this machine a release build");
            say(s, ", and the game has code only a development build has. Build both the same way (Unity's editor always "
                   "plays a development build).");
            return true;
        }
        say(s, "Different simulation: the game's code reads ");
        say(s, name);
        say(s, here && there ? ", which has a different value in each build"
               : here ? ", which this machine's build defines and the host's doesn't"
               : ", which the host's build defines and this machine's doesn't");
        if (debug && here != there) say(s, here ? " (a debug build here and a --release one there)" : " (a debug build there and a --release one here)");
        say(s, debug ? ". Build both the same way, or keep DEBUG out of simulated code." : ". Build both with the same --define symbols.");
        return true;
    }
    if (!host_only_symbols(host, ours, PURR_PART_READ)) return false;
    say(s, "Different simulation: the host's build defines a symbol the game's code reads that this machine's doesn't. "
           "Build both with the same --define symbols.");
    return true;
}

static void say_c(sentence *s, const purr_game *game, const parts_view *ours, const parts_view *host)
{
    say(s, "Different simulation: ");
    uint32_t matched = 0;
    for (uint32_t i = 0; i < ours->packages; i++) {
        const uint8_t *mine = ours->package + i * 2u;
        bool there = false;
        for (uint32_t j = 0; j < host->packages && !there; j++) there = memcmp(host->package + j * 2u, mine, 2) == 0;
        matched += there;
        if (there || host->packages_cut) continue;
        const char *name = own_name(game, i);
        if (!name[0]) say(s, "the game's own C files differ from the host's");
        else {
            say(s, "the C files of package ");
            say(s, name);
            say(s, " differ from the host's");
        }
        say(s, ". Build both from the same sources.");
        return;
    }
    say(s, !ours->packages_cut && !host->packages_cut && host->packages > matched
               ? "the host's build has C files this machine's doesn't. Build both from the same sources."
               : "a C file of the game or of a package differs from the host's. Build both from the same sources.");
}

static void say_symbols(sentence *s, const purr_game *game, const parts_view *ours, const parts_view *host)
{
    say(s, "Different simulation: the builds were given different --define symbols (");
    uint32_t said = 0, more = 0;
    const char *const which[3] = {"here: ", "the host: ", "another value on the host: "};
    for (int kind = 0; kind < 3; kind++) { // Defined here alone, on the host alone, on both with other values
        uint32_t in_kind = 0;
        for (uint32_t i = 0; i < ours->symbol_count; i++) {
            const uint8_t *mine = ours->symbol + i * PURR_PARTS_SYMBOL, *theirs;
            if (!symbol_differs(host, mine, &theirs) || !((mine[4] | (theirs ? theirs[4] : 0u)) & PURR_PART_COUNTS)) continue;
            const bool here = (mine[4] & PURR_PART_DEFINED) != 0, there = theirs && (theirs[4] & PURR_PART_DEFINED);
            if ((kind == 0 && !(here && !there)) || (kind == 1 && !(there && !here)) || (kind == 2 && !(here && there))) continue;
            if (said >= 3u) {
                more++;
                continue;
            }
            say(s, in_kind ? ", " : said ? "; " : "");
            if (!in_kind) say(s, which[kind]);
            const char *name = own_name(game, ours->packages + i);
            say_text(s, name, strlen(name) < 40u ? strlen(name) : 40u);
            in_kind++;
            said++;
        }
        if (kind == 1) {
            const uint32_t others = host_only_symbols(host, ours, PURR_PART_COUNTS);
            if (!others) continue;
            say(s, in_kind ? ", " : said ? "; " : "");
            if (!in_kind) say(s, which[1]);
            say_number(s, others);
            say(s, " this machine's build doesn't have");
            said++;
        }
    }
    if (more) {
        say(s, "; ");
        say_number(s, more);
        say(s, " more");
    }
    if (!said) say(s, "some the host's list left out");
    say(s, "). Build both with the same --define symbols.");
}

void purr_simulation_difference(const purr_game *game, const uint8_t *theirs, const uint32_t size, char out[PURR_MESSAGE_BYTES])
{
    sentence s = {out, 0};
    out[0] = '\0';
    parts_view ours, host;
    if (!parts_read(theirs, size, &host) || !own_parts(game, &ours)) {
        say(&s, "Different simulation: the host's build of the game is not this machine's. Build both from the same "
                "sources with the same purr.");
        return;
    }
    // purr's own, first: whatever else differs, one purr builds both before anything else can be compared
    if (host.other_layout || memcmp(host.purr, ours.purr, PURR_PARTS_DIGEST) != 0) {
        if (host.version_size == ours.version_size && memcmp(host.version, ours.version, ours.version_size) == 0) {
            say(&s, "Different simulation: the host's purr and this machine's are different builds of ");
            say_text(&s, (const char *)ours.version, ours.version_size);
        } else {
            say(&s, "Different simulation: the host runs purr ");
            say_text(&s, (const char *)host.version, host.version_size);
            say(&s, " and this machine ");
            say_text(&s, (const char *)ours.version, ours.version_size);
        }
        say(&s, ". Build both with the same purr.");
        return;
    }
    if (host.rest && ours.rest) {
        if (memcmp(host.code, ours.code, PURR_PARTS_DIGEST) != 0) {
            if (say_read_symbol(&s, game, &ours, &host)) return;
            say(&s, "Different simulation: the host's game (its simulated code, scenes or settings) is not this "
                    "machine's. Build both from the same sources.");
            return;
        }
        // The code the same but for what its assets hold: a mesh exported again, a file of the game's edited
        if (memcmp(host.assets, ours.assets, PURR_PARTS_DIGEST) != 0) {
            say(&s, "Different simulation: an asset the host's simulation reads (a file of the game's, or a mesh or "
                    "terrain its colliders have) is not this machine's. Build both from the same sources.");
            return;
        }
        if (memcmp(host.c, ours.c, PURR_PARTS_DIGEST) != 0) {
            say_c(&s, game, &ours, &host);
            return;
        }
        if (memcmp(host.symbols, ours.symbols, PURR_PARTS_DIGEST) != 0) {
            say_symbols(&s, game, &ours, &host);
            return;
        }
    }
    say(&s, "Different simulation: the host's build of the game is not this machine's. Build both from the same sources "
            "with the same purr.");
}

const char *purr_disconnect_sentence(const purr_disconnect_reason reason)
{
    switch (reason) {
    case PURR_DISCONNECT_FULL: return "The match is full. Try again later or join another match.";
    case PURR_DISCONNECT_CLOSED: return "The host closed the match to new players.";
    case PURR_DISCONNECT_DENIED: return "The server didn't accept this player. Sign in again, then join.";
    default: return "";
    }
}

struct purr_server {
    bool sharing; // Its session's: the tools' messages are read and sent (purr_session_share)
    purr_storage storage;     // What its last tick asked of the match's store (purr/storage.h)
    purr_storage_line stored; // ...and what the ticks before asked, on its way: carried out off this thread
    purr_storage held;        // With hold_store: what ticks asked whose records aren't known kept yet
    purr_preparation *preparation;
    purr_event_log preparation_events;
    purr_event_log *preparation_journals;
    // What handlers that wait for confirmation take of the ticks some player hasn't confirmed, for who is sent the
    // world again (skipped_events.h). A tick records it here while nobody on this machine hears it, and what a scene's
    // preparation sent is in it up to `prepared_kept` bytes
    skipped_events skipped;
    purr_event_log skipped_run;
    uint32_t prepared_kept;
    // What its start sent, for its player on this machine (purr_game.start_events), until its session hands it over
    // (start_server)
    purr_event_log start_heard;
    purr_server_desc desc;
    const purr_game *game;
    void *world;
    uint32_t tick;
    uint32_t history_cut; // Session ticks removed from the recorder's history by Continue From Here
    // Bytes of repairs by what changed that this update read from its worlds: past REPAIR_UPDATE_MOST, the repairs
    // still to start wait for the next update
    uint64_t repair_work;
    // Whole projections waiting to be prepared (connection.whole_wanted), the last one's place in their order, and
    // the bytes of them this update read from its worlds: past WHOLE_UPDATE_MOST, the rest wait for the next update
    uint32_t whole_waiting;
    uint64_t whole_asks;
    uint64_t whole_work;
    struct repair_start *repair_starts; // The repairs an update starts (a player's room each), or NULL before the first
    read_room read_rooms; // Room for what they read, used again
    // A kept tick's world the ring let go of, being let go of on the pool's threads (let_go): a pass over every page
    // it has, which goes on beside what follows the tick. NULL: none
    void *letting_go;
    purr_background letting;
    bool started;
    bool ended; // The match ran out of scenes (purr_game.ended): no more ticks
    bool over;  // ...and every player has its last one, or was given the time for it (ending)
    bool ending; // ...which an update has seen, first at ended_at
    double ended_at;
    bool closed; // Takes no one new, but the players on this machine (purr_session_close)
    double clock_start;
    uint32_t clock_base;
    uint32_t owes;       // Ticks it is behind the time and will still run (keep_owed), as each SERVER says
    uint32_t host_owes;  // ...of them, those its session keeps back from it (purr_session_update)
    purr_owed_ticks owed;
    purr_world_clock clock; // A split world's, whose ticks it runs (purr_server_set_clock)
    bool clocked;
    double now;
    uint64_t updates; // How many it has had
    double arrived; // When the datagram being read arrived, by its transport's clock (arrived_of)
    traffic traffic;
    uint32_t players;        // How many the game takes (purr_game_players): what the arrays by player have
    connection *connections; // Player n is connections[n]
    uint32_t (*events)[2];    // Joins and leaves before the next tick: EVENTS_PER_PLAYER for each player
    change *changes;          // The last ones that ran, oldest first: CHANGES_PER_PLAYER for each player
    uint32_t change_count;
    uint32_t *numbers;        // What each player's network calls it, as last said to the match (EVENT_NUMBER)
    uint32_t event_count;
    uint32_t command_player; // Next sender considered, so a busy player cannot starve the others
    command_queue own;       // Its machine's commands, with no player for their sender (purr_session_send_host_command)
    published *published;    // Big commands, by number (see `published`): PUBLISHED_MOST of players' at most,
    uint32_t published_count; // and as many shard messages as come (the orchestrator's)
    uint32_t published_room;
    uint32_t next_published;
    windows w;
    stored_frame *frames;
    // The whole world as last packed to send, which every player joining in
    // the same tick is sent, so a tick packs it once however many join. NULL
    // once nobody is sent it. A tick's pack is its players' (shared_pack): it
    // outlives its place here when another tick's takes it.
    struct shared_pack *pack;
    uint8_t *frame;  // The tick being made, then its inputs as they're made (frame_capacity each)
    uint8_t *packet; // PURR_NET_MTU
    uint8_t *input;  // An input: input_size, then its packed bytes
    uint8_t *packed; // max_input_bytes
    uint8_t *server_last; // The server's input last set, packed
    uint32_t server_last_size;
    uint8_t *scratch; // scratch_size: inputs and their deltas
    uint32_t *slot_at; // Where each slot's input is in the frame being made, in bits, and after those how many it has
    // The players' inputs that came before their ticks and that the others don't guess, in a game that hears them early
    // (session_early_host.h): the last EARLY_KEPT, by how many came. With visibility, whose each player here may have
    // too: a row of slots each (connection.early_row), as the `early_masks`th tick left it
    struct early_came *early;
    uint8_t *early_bits; // ...each packed for the players it goes to (early_pack)
    struct early_ready *early_ready; // Those that still wait for their tick, as they go out (early_get_ready)
    uint32_t *early_sure; // By player: from which tick on what others were told of its input is what it is (early_unsure)
    uint32_t early_count, early_masks;
    uint8_t *early_allowed;
    size_t early_allowed_room;
    purr_writer received_inputs; // Reused staging: no packet changes a connection until every input is valid.
    // Each player's cookie, kept after they leave so they can come back, and
    // since when they're away (0: here, or never was)
    uint64_t *cookies;
    uint8_t (*identities)[32];
    uint64_t *digests; // ...and each one's digest: all a server it went on from passed on
    // Numbers that go to somebody else than whoever the match knew by them, until that one's join has run: it says so
    // (EVENT_JOIN_REPLACING)
    purr_player_set replaced;
    double *away_since;
    uint64_t random;
    bool scoped_accounts; // Only session_identity produces tags suitable for sharing
    uint8_t account_salt[32]; // Public, stable across changes of host in an authenticated session
    uint8_t cookie_key[32]; // Private, never sent or snapshotted; cookie outputs cannot disclose the generator state.
    uint64_t cookie_count;
    // How its match started, for players to start it too (START_*), with
    // Time.dt, the seed it picked (in a game that has one) and, for
    // START_GIVEN, the game's purr_start
    uint8_t start_kind;
    float dt;
    uint32_t seed;
    uint8_t *start;
    purr_player_set present; // Players in the world it went on from, who haven't joined it yet (purr_server_desc.players)
    double present_until; // ...who leave then
    purr_player_set joining; // Players let in by the server before it, whose join that world hasn't (purr_server_desc.joining)
    kicked *kicks; // Players sent away, told so every update for a while
    // Players kept out for the rest of the match (purr_server_ban), by slot,
    // and what they're told when they try to come back
    purr_player_set banned;
    char (*ban_messages)[PURR_MESSAGE_BYTES];
    // Joins refused because the joiner's build is another (REFUSE_OTHER_GAME), one a joiner's nonce, and the last
    // nonces refused, which its HELLOs sent again bring back (purr_server_refused_builds)
    uint32_t refused_builds;
    uint32_t refused_nonces[REFUSED_KEPT];
    // Host migration: the room its players meet in again when it goes, and
    // what it last told them (see send_handover)
    char room_code[PURR_ROOM_CODE_LENGTH + 1];
    char room_key[PURR_ROOM_KEY_LENGTH + 1];
    uint64_t handover_hash;
    uint32_t handover_version;
    double handover_changed;
    double handover_sent;
    uint8_t *handover; // The record as last made, which goes in parts (handover_capacity)
    // Shard messages handed it for coming ticks (purr_server_inject), in order;
    // a big one has its download's number once published
    struct injected *injected;
    uint32_t injected_count, injected_room;
    purr_player_set admitted; // Players of a sharded world it takes though closed (purr_server_admit)
    bool carries;             // Its players' packets are for other servers' too (purr_server_carry_packets)...
    purr_writer carried;      // ...and these, each its size, its sender and what they sent, wait to be taken to them
    uint64_t packets_named;   // How many packets have named whom they're for
    // Its players on transports[0] (`local`) are its session's own, whose
    // worlds are its own (purr_client.mirror): nothing is sent or worked out
    // for them that only a world of their own would need (mirrors)
    bool mirrors_local;
    // This machine's player, while its session updates the server: its worlds
    // are the server's, shared after each tick, and what its local handlers
    // hear is what the tick sent (mirror_tick)
    purr_client *twin;
    // A tick run beside its session's frame (purr_session_desc.alongside): begun on the session's thread, its
    // systems, changes, handlers and hash on the pool's leading thread (purr_jobs.lead), and ended on the session's
    // thread again, at an update after (land). From its begin to its end `world` is the leading thread's alone, the
    // tick isn't counted in `tick`, and nothing of the server is read or changed but by tick_run.
    bool alongside;        // Its session wants them so, as of this update
    bool flying;
    bool flight_led;       // The leading thread took it: it's waited for there (purr_jobs.led)
    uint32_t flight_done;  // Atomic: tick_run returned
    double flew_at;        // The update's time it began at
    uint64_t flight_ns;    // What tick_run took, as its thread left it...
    uint64_t landed_ns;    // ...and of the last one that ended
    uint32_t flights;      // How many ended
    purr_client *flight_twin;
    struct ticking *flight;
    purr_jobs flight_jobs; // desc.jobs, with a profile of its own that goes into the host's as it lands
    purr_profile flight_profile;
    // Reusable scratch for projected ticks (freed in purr_server_destroy and commit_server)
    frame_inputs tick_batch;
    purr_writer client_frame_out;
    purr_writer client_frame_shared;
    purr_writer client_frame_inputs;
    purr_writer client_frame_commands;
    purr_player_id *tick_recipients;
    uint64_t *tick_hashes;
    bool *tick_came;
    uint8_t *tick_inputs_had;
    size_t tick_inputs_cap;
    purr_event_log *tick_journals;
};

// Whether `c` is this machine's own player, whose world is the server's
// (purr_client.mirror): it's sent no world, no frame and no download, and the
// server works out no projection for it.
static bool mirrors(const purr_server *s, const connection *c)
{
    return s->mirrors_local && c->local;
}

// How long what was sent may go unacknowledged before it's sent again. Over a reliable connection it's on its way
// however long that takes, a second and more where the network loses much, and a copy would only be in the way of
// what's new
static double resend_after(const uint32_t rtt_ms, const bool reliable)
{
    const double rtt = (double)rtt_ms / 1000.0, least = reliable ? RELIABLE_AGAIN : 0.05;
    return rtt * 1.5 > least ? rtt * 1.5 : least;
}

// A join or leave for the next tick, in order. A player who joins and leaves
// before the tick runs was never in the match: the two go together, so each
// player has at most two waiting (a leave, then a join) and none is ever lost.
// A number is one more a player at the most, before the join it comes with.
static void add_event(purr_server *s, const uint8_t kind, const uint32_t player)
{
    if (kind == EVENT_NUMBER) { // One waits for a player: the number it goes with is the last said (s->numbers)
        for (uint32_t i = 0; i < s->event_count; i++) {
            if (s->events[i][0] == EVENT_NUMBER && s->events[i][1] == player) return;
        }
    }
    if (kind == EVENT_LEAVE) {
        for (uint32_t i = s->event_count; i-- > 0;) {
            if (s->events[i][1] != player || s->events[i][0] == EVENT_NUMBER) continue;
            if (s->events[i][0] != EVENT_JOIN) break;
            memmove(s->events[i], s->events[i + 1u], (s->event_count - i - 1u) * sizeof s->events[0]);
            s->event_count--;
            return;
        }
    }
    const uint32_t most = EVENTS_PER_PLAYER * s->players;
    assert(s->event_count < most);
    if (s->event_count == most) return;
    s->events[s->event_count][0] = kind;
    s->events[s->event_count][1] = player;
    s->event_count++;
}

// A join or leave the tick that runs now has: kept for as long as a player may still have only a world from before it,
// which it would take the match over from (write_changes)
static void keep_change(purr_server *s, const uint8_t kind, const uint32_t player)
{
    const uint32_t most = CHANGES_PER_PLAYER * s->players;
    uint32_t old = 0;
    while (old < s->change_count && s->tick - s->changes[old].tick > s->w.history * HISTORY_MOST) old++;
    if (s->change_count - old == most) old++;
    s->change_count -= old;
    memmove(s->changes, s->changes + old, s->change_count * sizeof *s->changes);
    s->changes[s->change_count++] = (change){.tick = s->tick, .player = player, .kind = kind};
}

// A frame's next event: which, whose and, for a number, the number
static uint8_t read_event(purr_reader *r, uint32_t *player, uint32_t *number)
{
    const uint8_t kind = purr_read_u8(r);
    *player = purr_read_varint(r);
    *number = kind == EVENT_NUMBER ? purr_read_varint(r) : 0u;
    return kind;
}

// Past a frame's events
static void skip_events(purr_reader *r, const uint32_t events)
{
    uint32_t player, number;
    for (uint32_t i = 0; i < events && !r->failed; i++) read_event(r, &player, &number);
}

// A frame's event on `world`; false for one that is none
static bool apply_event(const purr_game *g, void *world, const uint8_t kind, const uint32_t player, const uint32_t number)
{
    const purr_player_id who = purr_player_from_index((int32_t)player);
    if (kind == EVENT_JOIN_REPLACING && g->player_replaced) g->player_replaced(world, who);
    if (kind == EVENT_JOIN || kind == EVENT_JOIN_REPLACING) g->player_joined(world, who);
    else if (kind == EVENT_LEAVE) g->player_left(world, who);
    else if (kind != EVENT_NUMBER) return false;
    else if (g->player_numbered) g->player_numbered(world, who, number);
    return true;
}

// Which event a join of `player` is: one of somebody else than whoever the match knew by that number says so
static uint8_t join_kind(const purr_server *s, const uint8_t kind, const uint32_t player)
{
    return kind == EVENT_JOIN && purr_players_has(&s->replaced, player) ? EVENT_JOIN_REPLACING : kind;
}

static void write_change(purr_writer *w, const uint8_t kind, const uint32_t player, const uint32_t tick)
{
    purr_write_u8(w, kind);
    purr_write_varint(w, player);
    purr_write_u32(w, tick);
}

// What its network calls `player`, said to the match where the game keeps it and it isn't what the match was last
// told: before the join it comes with; and `again`, whatever was told, for a player the world has already (it went
// on from another server's, whose network had its own numbers)
static void number_player(purr_server *s, const uint32_t player, const uint32_t number, const bool again)
{
    if (!s->game->player_numbered || (s->numbers[player] == number && !again)) return;
    s->numbers[player] = number;
    add_event(s, EVENT_NUMBER, player);
}

// A player fewer is sent this tick's pack, which goes once none of that tick's players is. A pack is counted by the
// players it's sent to, whichever tick the server has moved on to: one tick's count never frees another's bytes.
static void drop_pack(purr_server *s, shared_pack *pack)
{
    if (--pack->refs) return;
    if (s->pack == pack) s->pack = NULL;
    free(pack->bytes);
    free(pack);
}

// Lets go of what `c` is being sent: its own bytes, or its share of a tick's pack.
static void drop_snapshot(purr_server *s, connection *c)
{
    if (c->shared) {
        drop_pack(s, c->shared);
    } else {
        free(c->snapshot);
    }
    free(c->chunk_sent);
    free(c->chunk_fast);
    free(c->chunk_copies);
    free(c->chunk_had);
    c->snapshot = NULL;
    c->shared = NULL;
    c->chunk_sent = NULL;
    c->chunk_fast = NULL;
    c->chunk_copies = NULL;
    c->chunk_had = NULL;
}

// Chunks to a spare for a player, by the datagrams it's known to lose (the ticks' copies go by the same count,
// servers_read): none where it loses none or its first LOSS_SERVERS aren't counted yet (a player joining has
// none), a spare for 16 up to 2% lost, for 8 up to 5.6%, for 4 past that.
static uint32_t spare_group(const connection *c)
{
    if (c->reliable || !c->loss_counted || c->frame_copies <= FRAME_COPIES) return 0u;
    return c->frame_copies == FRAME_COPIES + 1u ? 16u : c->frame_copies == FRAME_COPIES + 2u ? 8u : SPARE_GROUP_LEAST;
}

// A repair by what changed that is big enough to be two updates' work: what changed is read from the worlds in the
// update that starts it, and its bytes are packed and sent in the next (finish_client_repair). A whole view arriving
// at a wide view distance is megabytes of new entities, and read and packed in one update it was that update's whole
// length. A pool with threads for work in the background packs it between the two updates, so the second waits for
// it only where it isn't done; without one the second update packs it. By the bytes read, so the same repairs are
// split, and sent in the same updates, whatever the machine and however many threads it has.
#define REPAIR_HEAVY (4u * 1024u * 1024u)
// What an update reads for repairs before those still to start wait for the next one: several players' whole views
// at once (a crowd through a portal, players joining together) were one update several times as long as a tick.
#define REPAIR_UPDATE_MOST REPAIR_HEAVY

// Whole projections: a player's world again (start_snapshot_on), a repair by the hash offer (offer_client_repair_on)
// and what a player lacks of one (send_client_lacking_on). Each reads everything a player may have of a world, once or
// twice, whatever changed, and what asks for them comes for many players at once: an outage that ends, a server that
// stalled, players who join or come back together. One for each of them in the update that asked was that update's
// whole length many times over (fifty players' worlds again in one update: 150 ms).
// So one that's asked for waits (connection.whole_wanted), and an update prepares them oldest first (prepare_wanted)
// until it has read WHOLE_UPDATE_MOST bytes of projections; the rest wait for the next update, in their order. The
// first of an update is always prepared, and it's prepared where it was before this (after the update's packets,
// after its repairs are read, after its sending), so one within the allowance is the same datagrams in the same
// update. By the bytes read, so the same on any machine with any number of threads.
#define WHOLE_UPDATE_MOST REPAIR_UPDATE_MOST
enum {
    WHOLE_NONE,
    WHOLE_LACKING, // What it lacks of the hashes it was offered (connection.whole_lacks)
    WHOLE_OFFER,   // A repair to connection.whole_tick by the hash offer, or a whole projection against its base
    WHOLE_WORLD,   // Its world again: in place of whatever else it waited for
};

// Nothing whole waits for the player any more.
static void unwant_whole(purr_server *s, connection *c)
{
    if (c->whole_wanted) s->whole_waiting--;
    c->whole_wanted = WHOLE_NONE;
    free(c->whole_lacks);
    c->whole_lacks = NULL;
    c->whole_lacks_size = 0;
}

// The player is to be sent a whole projection (`kind`), once an update has allowance for it. One already waiting
// keeps its place; its world again takes the place of anything else it waited for.
static void want_whole(purr_server *s, connection *c, const uint8_t kind)
{
    if (c->whole_wanted == WHOLE_WORLD) return;
    if (!c->whole_wanted) {
        c->whole_asked = ++s->whole_asks;
        s->whole_waiting++;
    }
    c->whole_wanted = kind;
}

typedef struct repair_making {
    repair_made made;       // Read, to be packed: emptied once it is
    uint32_t to;            // The tick it repairs to
    uint64_t update;        // The server's update that read it (purr_server.updates): it's sent in a later one
    bool as_now;            // The world as it is now, in place of the tick asked for: a stream's first (repair_as_it_is_now)
    const purr_jobs *jobs;  // The pool packing it (`job`), or NULL
    purr_background job;
    uint8_t *bytes;         // Packed
    uint32_t size;
} repair_making;

static void pack_making(void *context)
{
    repair_making *m = context;
    bool mostly_changed = false; // Never: one that could be isn't put off (may_be_mostly_changed)
    m->bytes = client_changes_pack(&m->made, &m->size, &mostly_changed);
}

// Puts off the packing and sending of what `made` read, a repair to `to`, until the next update.
static void put_off_repair(purr_server *s, connection *c, const repair_made *made, const uint32_t to, const bool as_now)
{
    repair_making *m = purr_alloc_zeroed(1, sizeof *m);
    m->made = *made;
    m->to = to;
    m->update = s->updates;
    m->as_now = as_now;
    c->making = m;
    const purr_jobs *jobs = s->desc.jobs;
    if (!jobs || !jobs->background || !jobs->help || jobs->threads < 2u) return;
    m->jobs = jobs;
    // (A helper: taken before the pool's other work, and the only kind this thread runs while it waits for it)
    m->job = (purr_background){.work = pack_making, .context = m, .helper = true};
    jobs->background(jobs->self, &m->job);
}

// Its bytes packed, on whichever thread: returns once they are.
static void packed_making(repair_making *m)
{
    if (m->jobs) {
        while (!__atomic_load_n(&m->job.done, __ATOMIC_ACQUIRE)) {
            if (!m->jobs->help(m->jobs->self, true)) purr_yield();
        }
        m->jobs = NULL;
    } else if (m->made.plan.data) pack_making(m);
}

static void drop_making(connection *c)
{
    if (!c->making) return;
    packed_making(c->making); // The pool may be at it
    free(c->making->bytes);
    free(c->making);
    c->making = NULL;
}

static void stop_sending(purr_server *s, connection *c)
{
    unwant_whole(s, c); // What it waited for was a part of what stops, or is asked for again by whoever stops it
    c->sending_world = c->sending_rewind = c->sending_edit = false;
    drop_making(c);
    drop_snapshot(s, c);
    free(c->front);
    c->front = NULL;
    c->front_size = 0;
    free_world(s->game, c->hashed);
    free(c->hashed);
    c->hashed = NULL;
    free_world(s->game, c->repair_base);
    free(c->repair_base);
    c->repair_base = NULL;
    purr_event_log_free(&c->repair_events);
    c->sending = false;
}

// Sends `bytes` (size `size`, to free()) in chunks, from the first; or with
// `shared`, that pack's bytes, which `c` is counted among the players of.
static void send_in_chunks(purr_server *s, connection *c, const uint8_t kind, uint8_t *bytes, const uint32_t size,
                           shared_pack *shared)
{
    drop_snapshot(s, c);
    c->snapshot = bytes;
    c->shared = shared;
    c->snapshot_number++;
    c->welcome_heard = false;
    c->snapshot_events = false;
    c->snapshot_kind = kind;
    c->snapshot_size = size;
    c->chunk_count = chunks_of(size, c->part);
    c->chunk_sent = calloc(c->chunk_count ? c->chunk_count : 1u, sizeof *c->chunk_sent);
    c->chunk_fast = calloc(c->chunk_count ? c->chunk_count : 1u, sizeof *c->chunk_fast);
    c->chunk_had = calloc(c->chunk_count ? c->chunk_count : 1u, sizeof *c->chunk_had);
    if (!c->chunk_sent || !c->chunk_fast || !c->chunk_had) purr_out_of_memory();
    c->chunk_ack = 0;
    c->chunk_top = 0;
    c->chunk_copies = kind >= SEND_CLIENT_WORLD && c->chunk_count && c->chunk_count < SPARE_LEAST
        ? purr_alloc_zeroed(c->chunk_count, sizeof *c->chunk_copies) : NULL;
    c->copy_room = 0;
    c->copy_tick = s->tick;
    c->copies_raised = false;
    c->chunks_gone = 0;
    c->spare_group = c->chunk_count >= SPARE_LEAST ? spare_group(c) : 0u;
    c->spares_gone = 0;
}

static const void *server_world_at(const purr_server *s, const uint32_t tick)
{
    if (tick == s->tick) return s->world;
    const stored_frame *f = &s->frames[tick % s->w.history];
    return f->tick == tick ? f->world : NULL;
}

// The world the player last confirmed whole (connection.verified_tick), or NULL
static const void *verified_of(const purr_server *s, const connection *c)
{
    return c->verified_kept ? server_world_at(s, c->verified_tick) : c->verified_world;
}

// Players whose confirmed world is the kept world of `tick`, which is about to go, get their own copy of it
static void keep_verified(purr_server *s, const uint32_t tick, const void *world)
{
    for (uint32_t p = 0; world && p < s->players; p++) {
        connection *c = &s->connections[p];
        if (!c->used || !c->verified_kept || c->verified_tick != tick) continue;
        if (!c->verified_world) c->verified_world = purr_alloc_zeroed(1, s->game->world_size);
        s->game->copy_world(c->verified_world, world);
        if (s->game->freeze_world) s->game->freeze_world(c->verified_world);
        c->verified_kept = false;
    }
}

static void start_snapshot(purr_server *s, connection *c);

// The ticks between a new stream's repairs. A stream that starts within a
// second of the last one's end means the client's own ticks still go otherwise
// than the server's, as all through it, and each of its repairs is a whole
// projection packed here and loaded there. So it repairs half as often as the
// last, its verified world that much further behind, as on a slower network.
// At the least often, one a quarter of a second, and no more than a quarter of
// the game's rewind window: the frames a client presents (its view times)
// must stay young enough for the server to rewind to. Once a stream ended and
// none was needed for a second, they start at every tick again.
static uint32_t repair_gap_after(const purr_server *s, const connection *c)
{
    const bool again = c->repair_stream_until > 0.0 && s->now - c->repair_stream_until <= 1.0;
    if (!again) return 1u;
    const float rewind = s->game->max_rewind > 0.0f ? s->game->max_rewind * 0.25f : 0.25f;
    const float seconds = rewind < 0.25f ? rewind : 0.25f;
    const uint32_t most = s->dt > 0.0f && seconds / s->dt >= 2.0f ? (uint32_t)(seconds / s->dt) : 1u;
    const uint32_t gap = c->repair_gap ? c->repair_gap * 2u : 2u;
    return gap < most ? gap : most;
}

// Whether the client already confirmed holding the complete frame for `to - 1`, which carries `to`'s projection hash.
static bool client_has_frame_hash(const connection *c, const uint32_t to)
{
    if (to <= c->frame_ack) return false;
    const uint32_t offset = (to - 1u) - c->frame_ack;
    return offset < FRAMES_SAID && ((c->frame_mask >> offset) & 1u) != 0;
}

// A repair by what changed for a player from the world it confirmed to the server's as it is now, in place of the
// one it asked for (of one tick, `size` bytes), where entities have come into its sight since that tick
// (connection.came_at): a view arriving (chunks shown over many ticks, a scene it came into), which its own run of
// the ticks after can't have either, so the repair asked for would be followed by another, a round trip later, for
// the rest. NULL where the later repair is no bigger or can't be made: the one asked for goes.
static bool repair_as_it_is_now(purr_server *s, const connection *c, const void *base, const purr_player_id player,
                                repair_made *made)
{
    const stored_frame *last = &c->client_frames[(s->tick - 1u) % s->w.history];
    const uint8_t *last_bytes = stored_frame_bytes(last);
    if (last->tick != s->tick - 1u || !last_bytes || last->size < 8u || s->tick - c->frame_ack > s->w.history) return false;
    purr_event_log events = {0};
    for (uint32_t t = c->frame_ack; t < s->tick; t++) {
        const stored_frame *frame = &c->client_frames[t % s->w.history];
        if (frame->tick != t || !frame->size) {
            purr_event_log_free(&events);
            return false;
        }
        for (uint32_t at = 0; at < frame->events.size;) {
            const purr_heard *heard = (const purr_heard *)(frame->events.bytes + at);
            at += heard->size;
            purr_event_log_copy(&events, &frame->events, heard, 0);
        }
    }
    purr_reader named = {last_bytes, last->size, 0, false};
    const uint64_t hash = purr_read_u64(&named);
    const bool read = client_changes_read(s->game, s->world, base, s->world, &events, player, c->frame_ack, s->tick,
                                          hash, !client_has_frame_hash(c, s->tick), c->repair_rows, NULL, 0u, &s->read_rooms, made);
    purr_event_log_free(&events);
    return read;
}

// Sends a repair by what changed to `to` (`bytes`, to free()); `as_now`: the world as it is now in place of the tick
// asked for, as a stream's first.
static void send_client_repair(purr_server *s, connection *c, uint8_t *bytes, const uint32_t size, const uint32_t to,
                               const bool as_now)
{
    if (as_now) {
        if (s->now >= c->repair_stream_until) c->repair_gap = repair_gap_after(s, c);
        c->repair_stream_until = s->now + 1.0;
        c->repair_streamed = to;
    }
    stop_sending(s, c);
    c->snapshot_tick = to;
    c->snapshot_stream = s->now < c->repair_stream_until;
    c->sending = true;
    send_in_chunks(s, c, SEND_CLIENT_REPAIR, bytes, size, NULL);
}

// A big repair read in the last update (connection.making) is sent, packed here unless the pool has packed it.
static void finish_client_repair(purr_server *s, connection *c)
{
    repair_making *m = c->making;
    c->making = NULL;
    packed_making(m);
    // (Sending already, or about to be: something else started meanwhile, a whole world)
    if (m->bytes && !c->sending && !c->whole_wanted) send_client_repair(s, c, m->bytes, m->size, m->to, m->as_now);
    else free(m->bytes);
    free(m);
}

// A repair an update starts for a player. Its three steps are apart so that the packing, which reads no world, can go
// on the pool for every player at once (repairs_pack): read in the connections' order (repair_read), all of them
// packed, then each sent, or its world sent again, in the connections' order (repair_send). What each player is sent,
// and when, is what it was with the steps one after the other for each player: the reads and their order are, and
// the packing is a function of the bytes read.
typedef enum repair_kind {
    REPAIR_NONE,     // Nothing to send this update: not one to start now, or put off (connection.making)
    REPAIR_SNAPSHOT, // Its world again (WHOLE_WORLD)
    REPAIR_READ,     // What changed was read (`made`, and `made_now` where it's arriving): packed, then sent
    REPAIR_OFFER,    // The hash offer, or a whole projection against its base (WHOLE_OFFER)
} repair_kind;

typedef struct repair_start {
    connection *c;
    uint32_t tick;
    const said_run *own; // The player's own run it's made against, or NULL
    repair_kind kind;
    const void *world, *base;
    purr_event_log events;
    uint64_t alike;      // The ticks of that run whose journals are the same here (a bit each), which `events` hasn't
    repair_made made, made_now;
    bool read, arriving;
    // What it read counts against REPAIR_UPDATE_MOST: bytes of `now` (purr_server.repair_work)
    uint64_t work;
    // Read but too big for this update to pack (REPAIR_HEAVY): put off (put_off_repair) as it's started, `made_now`
    // (as it is now) or `made`
    enum { PUT_OFF_NONE, PUT_OFF_NOW, PUT_OFF_READ } put_off;
    // Packed (repairs_pack)
    uint8_t *bytes, *now;
    uint32_t size, size_now;
    bool mostly_changed, mostly_now;
    bool packed;
    purr_background job; // Packing it on the pool (repair_post), where `posted`
    bool posted;
    bool read_done; // Read on the pool (repairs_read)
} repair_start;

// The worlds a repair to `tick` goes between for a player (the one it confirmed, `base`, and the tick's, `world`) and
// what it heard between them, added to `events`. False where they aren't all kept any more: its world goes again.
// It reads the server's kept worlds and the player's connection, and writes `events` alone; and, given what the
// player said of its own run (`own`), `alike`, a bit for each tick whose journal is the player's too and is left out.
static bool repair_ends(const purr_server *s, const connection *c, const uint32_t tick, const void **world,
                        const void **base, const said_run *own, uint64_t *alike, purr_event_log *events)
{
    const void *verified = verified_of(s, c);
    *world = server_world_at(s, tick);
    *base = verified && c->verified_tick == c->frame_ack ? verified : server_world_at(s, c->frame_ack);
    if (!*world || !*base || tick - c->frame_ack > s->w.history) return false;
    for (uint32_t t = c->frame_ack; t < tick; t++) {
        const stored_frame *frame = c->client_frames ? &c->client_frames[t % s->w.history] : NULL;
        if (!frame || frame->tick != t || !frame->size) {
            purr_event_log_free(events);
            return false;
        }
        const uint32_t digest = own ? own->journals[t - c->frame_ack] : 0u;
        if (digest && digest == purr_events_digest(&frame->events)) {
            *alike |= 1ull << (t - c->frame_ack);
            continue;
        }
        for (uint32_t at = 0; at < frame->events.size;) {
            const purr_heard *heard = (const purr_heard *)(frame->events.bytes + at);
            at += heard->size;
            purr_event_log_copy(events, &frame->events, heard, 0);
        }
    }
    return true;
}

// Reads what changed for a player (`c`, a repair to `tick`). It changes nothing but `r` and the room it reads into
// (purr_server.read_rooms, under its lock), and what it reads is a function of the server's worlds and the player's
// connection alone, so the repairs of several players are read on several threads at once (repairs_read): the
// update then starts them in the connections' order (repair_take), as it would have read them one after another.
static void repair_read(purr_server *s, connection *c, const uint32_t tick, const said_run *own, repair_start *r)
{
    *r = (repair_start){.c = c, .tick = tick, .own = own, .kind = REPAIR_NONE};
    if (tick <= c->frame_ack || tick > s->tick || c->sending || c->making) return;
    const void *world, *base;
    if (!repair_ends(s, c, tick, &world, &base, own, &r->alike, &r->events)) { r->kind = REPAIR_SNAPSHOT; return; }
    r->world = world;
    r->base = base;
    const purr_player_id player = purr_player_from_index((int32_t)(c - s->connections));
    // What changed for the player, entity by entity, unless most of it is entities it already had, where
    // comparing its own run of the tick (offer_client_repair) may send far less
    const stored_frame *last = c->client_frames ? &c->client_frames[(tick - 1u) % s->w.history] : NULL;
    const uint8_t *last_bytes = last ? stored_frame_bytes(last) : NULL;
    if (!s->game->client_changes || !last || last->tick != tick - 1u || !last_bytes || last->size < 8u) {
        r->kind = REPAIR_OFFER;
        return;
    }
    purr_reader named = {last_bytes, last->size, 0, false};
    const uint64_t hash = purr_read_u64(&named);
    // A view arriving: everything that has come since goes with it, and what comes after as a stream's. The
    // world as it is now is read first, and where that is big it goes, packed and sent in the next update: the
    // tick asked for is then no more than a part of it, and isn't read at all.
    // (Not against the player's own run, which goes as far as the server was likely to be as it asked: what came since
    // costs it a repair more, and all that moved, sent as it is now, many times what it lacks)
    r->arriving = !own && tick < s->tick && c->came_at > tick && repair_as_it_is_now(s, c, base, player, &r->made_now);
    if (r->arriving) {
        r->work += r->made_now.now.size;
        if (r->made_now.now.size >= REPAIR_HEAVY && !may_be_mostly_changed(&r->made_now)) {
            purr_event_log_free(&r->events);
            r->put_off = PUT_OFF_NOW;
            return;
        }
    }
    r->read = client_changes_read(s->game, world, base, s->world, &r->events, player, c->frame_ack, tick, hash,
                                  !client_has_frame_hash(c, tick), c->repair_rows, own, r->alike, &s->read_rooms, &r->made);
    if (r->read) {
        r->work += r->made.now.size;
        // A big one is packed and sent in the next update, where it can't turn out to be one for the hash
        // offer, which needs this update's worlds
        if (r->made.now.size >= REPAIR_HEAVY && !r->arriving && !may_be_mostly_changed(&r->made)) {
            purr_event_log_free(&r->events);
            r->put_off = PUT_OFF_READ;
            return;
        }
    }
    r->kind = REPAIR_READ;
}

// What a repair read and its update didn't start lets go (repairs_read: read past what the update reads).
static void repair_drop(repair_start *r)
{
    purr_event_log_free(&r->events);
    free_repair_made(&r->made);
    free_repair_made(&r->made_now);
    free(r->bytes);
    free(r->now);
    r->bytes = r->now = NULL;
    r->kind = REPAIR_NONE;
}

// A repair read is started, in the connections' order: what it read counts against the update's allowance, and a big
// one is put off to the next update. Its kind is then REPAIR_NONE where it has nothing to send in this one.
static void repair_take(purr_server *s, repair_start *r)
{
    s->repair_work += r->work;
    if (r->put_off == PUT_OFF_NOW) put_off_repair(s, r->c, &r->made_now, s->tick, true);
    else if (r->put_off == PUT_OFF_READ) put_off_repair(s, r->c, &r->made, r->tick, false);
    if (r->put_off != PUT_OFF_NONE) *r = (repair_start){.c = r->c, .tick = r->tick, .kind = REPAIR_NONE};
}

// Packs what was read for one repair: on any thread, as it reads no world. `made_now` is packed whatever `made`
// comes to, where it was read, though it goes only where `made` is a repair by changes: the same bytes either way.
static void repair_pack(repair_start *r)
{
    if (r->kind != REPAIR_READ || r->packed) return;
    r->packed = true;
    if (r->read) r->bytes = client_changes_pack(&r->made, &r->size, &r->mostly_changed);
    if (r->arriving) r->now = client_changes_pack(&r->made_now, &r->size_now, &r->mostly_now);
}

// A repair read and packed that isn't one by what changed after all is a whole projection, which waits its turn
// (want_whole, prepare_wanted): the player's world again, or a repair by the hash offer, where what changed couldn't
// be read or is mostly other values of entities the player had. True where it was one: nothing is left of it to send.
static bool repair_wants_whole(purr_server *s, repair_start *r)
{
    connection *c = r->c;
    if (r->kind == REPAIR_SNAPSHOT) {
        want_whole(s, c, WHOLE_WORLD);
    } else if (r->kind == REPAIR_OFFER || (r->kind == REPAIR_READ && !(r->bytes && !r->mostly_changed))) {
        want_whole(s, c, WHOLE_OFFER);
        if (c->whole_wanted == WHOLE_OFFER) c->whole_tick = r->tick;
    } else {
        return false;
    }
    purr_event_log_free(&r->events); // (Gathered again as it's prepared: repair_ends)
    free(r->now);
    free(r->bytes);
    r->now = r->bytes = NULL;
    r->kind = REPAIR_NONE;
    return true;
}

static void repair_send(purr_server *s, repair_start *r)
{
    connection *c = r->c;
    if (r->kind != REPAIR_READ) return;
    purr_event_log_free(&r->events);
    uint8_t *bytes = r->bytes;
    uint32_t size = r->size, to = r->tick;
    uint8_t *now = r->now;
    if (now && !r->mostly_now && r->size_now > size + size / 4u) {
        free(bytes);
        bytes = now;
        size = r->size_now;
        to = s->tick;
    } else {
        free(now);
        now = NULL;
    }
    send_client_repair(s, c, bytes, size, to, now != NULL);
}

static void repair_pack_job(void *context)
{
    repair_pack(context);
}

// A repair just read is handed to the pool's threads for work in the background, where it has two or more, to be
// packed while the next players' are read (repairs_packed waits for it); else it's packed there.
static void repair_post(const purr_server *s, repair_start *r)
{
    const purr_jobs *jobs = s->desc.jobs;
    if (r->kind != REPAIR_READ || !jobs || !jobs->background || !jobs->help || jobs->threads < 2u) return;
    // (A helper: taken before the pool's other work, and the only kind a thread runs while it waits for one)
    r->job = (purr_background){.work = repair_pack_job, .context = r, .helper = true};
    r->posted = true;
    jobs->background(jobs->self, &r->job);
}

// Every repair the update read, packed: waits for those on the pool, helping, and packs the others here.
static void repairs_packed(const purr_server *s, repair_start *starts, const uint32_t count)
{
    const purr_jobs *jobs = s->desc.jobs;
    for (uint32_t i = 0; i < count; i++) {
        repair_start *r = &starts[i];
        if (!r->posted) {
            repair_pack(r);
            continue;
        }
        while (!__atomic_load_n(&r->job.done, __ATOMIC_ACQUIRE)) {
            if (!jobs->help(jobs->self, true)) purr_yield();
        }
        r->posted = false;
    }
}

// The repairs an update may start, read on the pool's threads (repairs_read): `starts` are the players whose repair is
// due, in the connections' order, each with its `c` and `tick`. Which of them the update starts is the longest run of
// them, from the first, whose reads before each are under REPAIR_UPDATE_MOST: as one thread reading them in turn
// would start them. Threads read them ahead of knowing which; `stop` is where that run ends once the reads before it
// are all in (`settled`, `work`), and none past it is begun after, nor one that those before it read so far are
// already that much for. What's read past it is let go. A read's `r` is its thread's alone until it's `done`.
typedef struct repair_reads {
    purr_server *s;
    repair_start *starts;
    uint32_t count;
    // The order they're taken in: views arriving first (connection.came_at), most likely the longest to read, so
    // the update doesn't wait for one begun last. Only when each is read goes by it, never which are started
    uint32_t *order;
    uint32_t *done;  // Each: read (atomic, set with release once its `works` is)
    uint64_t *works; // ...and what it read (repair_start.work)
    uint32_t next;    // The next of `order` to take (atomic)
    uint32_t stop;    // The first the update doesn't start, once it's known; `count` until then (atomic)
    uint32_t settled; // Every one before it is read, and `work` is what they read (under `lock`)
    uint64_t work;
    uint32_t lock;
} repair_reads;

static void repairs_read_work(void *context, const uint32_t thread)
{
    (void)thread;
    repair_reads *rr = context;
    // (The thread's heaps for text, which the reads set to their worlds', are as they were after: a thread of the
    // pool may be in the midst of other work of its own)
    const purr_engine *const engine = purr_engine_of(rr->s->game);
    purr_heaps *heaps[PURR_WORLD_HEAPS];
    engine->text_keep(heaps);
    for (;;) {
        const uint32_t taken = __atomic_fetch_add(&rr->next, 1u, __ATOMIC_RELAXED);
        if (taken >= rr->count) break;
        const uint32_t i = rr->order[taken];
        if (i >= __atomic_load_n(&rr->stop, __ATOMIC_ACQUIRE)) continue; // Past what the update starts
        // ...or known to be, by what those before it that are read so far read (where several views arrive at once)
        uint64_t before = 0;
        for (uint32_t j = 0; j < i; j++) {
            if (__atomic_load_n(&rr->done[j], __ATOMIC_ACQUIRE)) before += rr->works[j];
        }
        if (before >= REPAIR_UPDATE_MOST) continue;
        repair_start *r = &rr->starts[i];
        repair_read(rr->s, r->c, r->tick, r->own, r);
        repair_pack(r); // (Its bytes are those it read: packed here, so the update waits for nothing after its reads)
        rr->works[i] = r->work;
        __atomic_store_n(&rr->done[i], 1u, __ATOMIC_RELEASE);
        while (__atomic_exchange_n(&rr->lock, 1u, __ATOMIC_ACQUIRE)) purr_yield();
        while (rr->settled < rr->count && __atomic_load_n(&rr->done[rr->settled], __ATOMIC_ACQUIRE)) {
            if (rr->work >= REPAIR_UPDATE_MOST) {
                __atomic_store_n(&rr->stop, rr->settled, __ATOMIC_RELEASE);
                break;
            }
            rr->work += rr->works[rr->settled];
            rr->settled++;
        }
        __atomic_store_n(&rr->lock, 0u, __ATOMIC_RELEASE);
    }
    engine->text_put_back(heaps);
}

// Reads the repairs of `count` players (`starts`, each with its `c` and `tick`) on the pool's threads, as many at once
// as there are threads, so far as the update starts them (repair_reads); each read says so in its `read_done`. Every
// world they read is one whose pages' hashes are kept (each tick's, as it's hashed after it), and nothing of the
// match's memo is written (purr_client_memo_share), so they read and write nothing another reads.
static void repairs_read(purr_server *s, repair_start *starts, const uint32_t count)
{
    const purr_jobs *jobs = s->desc.jobs;
    // The worlds they compare that a frozen world's hash is kept for (each kept tick's, each player's confirmed one),
    // hashed here first: two threads then never work one out at once, the first time it's asked for
    for (uint32_t i = 0; s->game->freeze_world && i < count; i++) {
        const connection *c = starts[i].c;
        const void *world = server_world_at(s, starts[i].tick);
        const void *verified = verified_of(s, c);
        const void *base = verified && c->verified_tick == c->frame_ack ? verified : server_world_at(s, c->frame_ack);
        if (world && world != s->world) (void)s->game->hash_world(world);
        if (base && base != s->world) (void)s->game->hash_world(base);
    }
    repair_reads rr = {.s = s, .starts = starts, .count = count, .stop = count};
    rr.order = purr_alloc_zeroed(count, sizeof *rr.order);
    rr.done = purr_alloc_zeroed(count, sizeof *rr.done);
    rr.works = purr_alloc_zeroed(count, sizeof *rr.works);
    uint32_t taken = 0;
    for (uint32_t pass = 0; pass < 2u; pass++) {
        for (uint32_t i = 0; i < count; i++) {
            const bool arriving = starts[i].tick < s->tick && starts[i].c->came_at > starts[i].tick;
            if (arriving == (pass == 0u)) rr.order[taken++] = i;
        }
    }
    jobs->run(jobs->self, repairs_read_work, &rr);
    for (uint32_t i = 0; i < count; i++) starts[i].read_done = rr.done[i] != 0u;
    free(rr.order);
    free(rr.done);
    free(rr.works);
}

// A repair by the hash offer (the player's own run of the tick compared block by block), or failing that a whole
// projection against the world it confirmed: where what changed couldn't be read, or is mostly other values of
// entities the player had.
// The projections' bytes it reads are added to `read` (purr_server.whole_work). Called with the pool handed to the
// thread (prepare_wanted): a whole projection is read on the pool (client_state).
static void offer_client_repair_on(purr_server *s, connection *c, const uint32_t tick, const void *world,
                                   const void *base, purr_event_log events, uint64_t *read)
{
    const purr_player_id player = purr_player_from_index((int32_t)(c - s->connections));
    uint32_t size = 0;
    uint32_t canonical_size = 0, hashes_size = 0;
    uint8_t *canonical = s->game->client_state(world, player, &canonical_size);
    *read += canonical_size;
    uint8_t *hashes = canonical && canonical_size >= CLIENT_HASH_MIN_BYTES
        ? purr_recipient_hashes(canonical, canonical_size, &hashes_size) : NULL;
    free(canonical);
    if (hashes) {
        stop_sending(s, c);
        c->hashed = purr_alloc_zeroed(1, s->game->world_size);
        c->repair_base = purr_alloc_zeroed(1, s->game->world_size);
        s->game->copy_world(c->hashed, world);
        s->game->copy_world(c->repair_base, base);
        c->repair_base_tick = c->frame_ack;
        c->repair_events = events;
        c->snapshot_tick = tick;
        c->snapshot_stream = s->now < c->repair_stream_until;
        c->sending = true;
        send_in_chunks(s, c, SEND_CLIENT_HASHES, hashes, hashes_size, NULL);
        return;
    }
    uint8_t *bytes = pack_client_state(s->game, world, base, base, &events, player, c->frame_ack, tick, &size, NULL, 0, read);
    purr_event_log_free(&events);
    if (!bytes) return;
    stop_sending(s, c);
    c->snapshot_tick = tick;
    c->snapshot_stream = s->now < c->repair_stream_until;
    c->sending = true;
    send_in_chunks(s, c, SEND_CLIENT_REPAIR, bytes, size, NULL);
}

// What a player said its world lacks of the hashes it was offered is kept until an update has allowance for the
// projections it's packed from (prepare_wanted). The transfer stays the hashes' until then, and what the player says
// again meanwhile is the same.
static void want_client_lacking(purr_server *s, connection *c, const uint8_t *needs, const uint32_t needs_size)
{
    if (c->whole_wanted > WHOLE_LACKING || needs_size > LACKS_BYTES) return;
    uint8_t *kept = malloc(needs_size ? needs_size : 1u);
    if (!kept) purr_out_of_memory();
    memcpy(kept, needs, needs_size);
    want_whole(s, c, WHOLE_LACKING);
    free(c->whole_lacks);
    c->whole_lacks = kept;
    c->whole_lacks_size = needs_size;
    c->whole_lacks_number = c->snapshot_number;
}

// The projections' bytes it reads are added to `read`; called with the pool handed to the thread (prepare_wanted).
static void send_client_lacking_on(purr_server *s, connection *c, const uint8_t *needs, const uint32_t needs_size,
                                   uint64_t *read)
{
    if (!c->hashed || !c->repair_base) return;
    const purr_player_id player = purr_player_from_index((int32_t)(c - s->connections));
    purr_reader header = {c->snapshot, c->snapshot_size, 0, false};
    const uint32_t count = purr_read_u32(&header);
    if (header.failed) return;
    const uint32_t blocks = count / PURR_RECIPIENT_BLOCK_BYTES + (count % PURR_RECIPIENT_BLOCK_BYTES != 0);
    const uint32_t mask_size = blocks / 8u + (blocks % 8u != 0);
    bool valid = needs_size == mask_size && needs_size <= LACKS_BYTES;
    if (valid && blocks % 8u) valid = (needs[needs_size - 1u] >> (blocks % 8u)) == 0;
    uint32_t missing = 0;
    for (uint32_t i = 0; valid && i < blocks; i++) missing += (needs[i / 8u] >> (i % 8u)) & 1u;
    if (!valid) return;
    // If the comparison endpoint was unavailable or differs almost everywhere,
    // retain the ordinary acknowledged-baseline codec and its bounded transfer.
    bool patch = missing <= blocks / 2u;
    uint32_t size = 0;
    uint8_t *bytes = pack_client_state(s->game, c->hashed, c->repair_base, c->repair_base,
        &c->repair_events, player, c->repair_base_tick, c->snapshot_tick, &size, patch ? needs : NULL, patch ? needs_size : 0u, read);
    if (!bytes) return;
    // A modest fraction of a huge projection can still be much larger than
    // its sparse acknowledged-tick delta. Compare real encoded sizes when
    // missing spans exceed 64 KiB; tiny same-tick repairs keep their cheap path.
    if (patch && missing > (64u * 1024u) / PURR_RECIPIENT_BLOCK_BYTES) {
        uint32_t baseline_size = 0;
        uint8_t *baseline = pack_client_state(s->game, c->hashed, c->repair_base, c->repair_base,
            &c->repair_events, player, c->repair_base_tick, c->snapshot_tick, &baseline_size, NULL, 0, read);
        if (baseline && baseline_size < size) {
            free(bytes);
            bytes = baseline;
            size = baseline_size;
            patch = false;
        } else free(baseline);
    }
    send_in_chunks(s, c, patch ? SEND_CLIENT_PATCH : SEND_CLIENT_REPAIR, bytes, size, NULL);
}

// The hashes of the world's pages, after how the match started (see SEND_HASHES).
static uint8_t *hashes_of(const purr_server *s, const void *world, uint32_t *size)
{
    const purr_game *g = s->game;
    uint32_t list_size;
    uint8_t *list = g->hash_pages(world, &list_size);
    const uint32_t start = s->start_kind == START_GIVEN ? g->start_size : 0u;
    purr_writer w = {.grows = true};
    purr_write_u8(&w, s->start_kind);
    uint32_t dt;
    memcpy(&dt, &s->dt, 4);
    purr_write_u32(&w, dt);
    if (g->seeded) purr_write_u32(&w, s->seed);
    purr_write_bytes(&w, s->start, start);
    purr_write_bytes(&w, list, list_size);
    free(list);
    if (w.overflow) purr_out_of_memory();
    *size = w.size;
    return w.data;
}

// Whether what `c` hasn't confirmed is kept for it: a player on another machine where it's heard, from its first world on
static bool keeps_for(const purr_server *s, const connection *c)
{
    return c->used && c->greeted && c->hears_confirmed && c->snapshot_number && !mirrors(s, c);
}

// Whether the next tick's events are kept for the players who may be sent the world again, the same for all of them
// (where the match hides state each has its own: connection.skipped)
static bool keeps_events(const purr_server *s)
{
    if (!s->game->verified_event || s->game->client_state) return false;
    for (uint32_t p = 0; p < s->players; p++) {
        if (keeps_for(s, &s->connections[p])) return true;
    }
    return false;
}

// Keeps what `tick` recorded in `log`, from `at` on: for `c`, or for every player
static void keep_events(purr_server *s, connection *c, const purr_event_log *log, const uint32_t at, const uint32_t tick)
{
    skipped_events *k = c ? &c->skipped : &s->skipped;
    uint32_t from = c ? c->events_from : UINT32_MAX;
    for (uint32_t p = 0; !c && p < s->players; p++) {
        const connection *o = &s->connections[p];
        if (keeps_for(s, o) && o->events_from < from) from = o->events_from;
    }
    purr_skipped_let_go(k, from);
    purr_skipped_keep(k, s->game, log, at, tick);
}

// A player has the ticks before `frame_ack`, and heard what they sent
static void events_had(const purr_server *s, connection *c, const uint32_t frame_ack)
{
    if (c->snapshot_number && frame_ack <= s->tick && frame_ack > c->events_from) c->events_from = frame_ack;
}

// The ticks since are another history's, or what they sent is another build's: nobody hears of them
static void forget_events(purr_server *s)
{
    purr_skipped_free(&s->skipped);
    purr_event_log_free(&s->skipped_run);
    for (uint32_t p = 0; p < s->players; p++) {
        connection *c = &s->connections[p];
        purr_skipped_free(&c->skipped);
        c->events_from = s->tick;
    }
}

// A world goes to `c`, with what its handlers have yet to hear in front of it where there is any (connection.front).
// `bytes` or `shared` as in send_in_chunks.
static void send_world(purr_server *s, connection *c, const uint8_t kind, uint8_t *bytes, const uint32_t size, shared_pack *shared)
{
    if (!c->front) {
        send_in_chunks(s, c, kind, bytes, size, shared);
        return;
    }
    if (size > UINT32_MAX - c->front_size) purr_out_of_memory();
    uint8_t *both = purr_alloc((size_t)c->front_size + size);
    memcpy(both, c->front, c->front_size);
    if (size) memcpy(both + c->front_size, bytes, size);
    if (shared) drop_pack(s, shared);
    else free(bytes);
    send_in_chunks(s, c, kind, both, c->front_size + size, NULL);
    c->snapshot_events = true;
    free(c->front);
    c->front = NULL;
    c->front_size = 0;
}

// The world as it is now, before the next tick, to send it: whole, or for a
// player with a world to build it from (or that can start the match itself,
// over a network), its pages' hashes first. A world that goes in one update
// anyway goes whole: the hashes would only cost it a round trip.
// What it reads or packs of the world is added to `read` (purr_server.whole_work).
static void start_snapshot_on(purr_server *s, connection *c, uint64_t *read);

// A player's world again now, whatever the update's allowance (a hot reload's: every transfer of the old build's
// starts again as the new one takes over). Anything else asks for it and waits its turn: want_whole(WHOLE_WORLD).
static void start_snapshot(purr_server *s, connection *c)
{
    const purr_engine *const engine = purr_engine_of(s->game);
    const purr_jobs *const loops = engine->loops_enter(s->desc.jobs); // A whole projection is read on the pool (client_state)
    start_snapshot_on(s, c, &s->whole_work);
    engine->loops_leave(loops);
}

static void start_snapshot_on(purr_server *s, connection *c, uint64_t *read)
{
    const purr_game *g = s->game;
    const bool verified = c->verified_world || c->verified_kept;
    const void *had = g->client_state && c->has_world
        ? (verified ? verified_of(s, c) : server_world_at(s, c->frame_ack)) : NULL;
    const uint32_t had_tick = verified ? c->verified_tick : c->frame_ack;
    stop_sending(s, c);
    c->snapshot_tick = s->tick;
    c->snapshot_stream = false;
    c->sending = true;
    c->sending_world = true;
    c->frame_ack = s->tick;
    c->frame_mask = 0;
    c->catching_up = true;
    memset(c->frame_sent, 0, s->w.history * sizeof *c->frame_sent);
    if (mirrors(s, c)) { // A transfer named and empty: the player takes the server's world as it is
        c->catching_up = false;
        send_in_chunks(s, c, g->client_state ? SEND_CLIENT_WORLD : SEND_WORLD, NULL, 0, NULL);
        return;
    }
    if (!c->snapshot_number) { // Its first: what was before is nothing to it
        c->events_from = s->tick;
    } else if (g->verified_event) {
        purr_writer front = {.grows = true};
        purr_skipped_pack(g->client_state ? &c->skipped : &s->skipped, g, c->events_from, s->tick, &front);
        if (front.overflow) purr_out_of_memory();
        c->front = front.data;
        c->front_size = front.size;
    }
    if (g->client_state) {
        uint32_t size = 0;
        const purr_player_id player = purr_player_from_index((int32_t)(c - s->connections));
        purr_event_log causes = {0};
        const uint32_t oldest = s->tick > s->w.history ? s->tick - s->w.history : 0u;
        for (uint32_t t = had && had_tick > oldest ? had_tick : oldest; had && t < s->tick; t++) {
            const stored_frame *frame = c->client_frames ? &c->client_frames[t % s->w.history] : NULL;
            if (!frame || frame->tick != t) continue;
            for (uint32_t at = 0; at < frame->events.size;) {
                const purr_heard *heard = (const purr_heard *)(frame->events.bytes + at);
                at += heard->size;
                if (heard->event == PURR_HEARD_DESTROYED_CAUSE) purr_event_log_copy(&causes, &frame->events, heard, 0);
            }
        }
        uint8_t *bytes = pack_client_state(g, s->world, NULL, had, &causes, player, 0, s->tick, &size, NULL, 0, read);
        purr_event_log_free(&causes);
        if (!bytes) { c->sending = c->sending_world = false; return; }
        send_world(s, c, SEND_CLIENT_WORLD, bytes, size, NULL);
        return;
    }
    const bool base = c->has_world || (c->can_start && s->start_kind != START_UNKNOWN && !c->local);
    const bool big = !g->pack_world || g->pack_world(s->world, NULL, 0) > CHUNK * CHUNKS_PER_UPDATE;
    c->hashed = base && big && g->hash_pages ? calloc(1, g->world_size) : NULL;
    if (c->hashed) g->copy_world(c->hashed, s->world);
    if (c->hashed) {
        uint32_t size;
        uint8_t *bytes = hashes_of(s, c->hashed, &size);
        *read += size;
        send_in_chunks(s, c, SEND_HASHES, bytes, size, NULL);
        return;
    }
    uint8_t asset_pack[32];
    assets_of(g, asset_pack);
    if (memcmp(asset_pack, c->asset_pack, 32) == 0 && memcmp(asset_pack, (uint8_t[32]){0}, 32) != 0) {
        uint32_t size;
        uint8_t *bytes = g->pack_delta(s->world, NULL, NULL, 0, true, &size);
        *read += size;
        send_world(s, c, SEND_WORLD, bytes, size, NULL);
        return;
    }
    // The whole world: packed once a tick, however many join in it. An
    // earlier tick's pack that players are still being sent stays theirs.
    if (!s->pack || s->pack->tick != s->tick) {
        shared_pack *made = purr_alloc_zeroed(1, sizeof *made);
        made->tick = s->tick;
        made->bytes = g->pack_delta(s->world, NULL, NULL, 0, false, &made->size);
        *read += made->size; // (Once: the players after it this tick share it)
        s->pack = made;
    }
    s->pack->refs++;
    send_world(s, c, SEND_WORLD, s->pack->bytes, s->pack->size, s->pack);
}

// It said which pages of the hashed world its own lacks: those, as a delta.
static void send_lacking(purr_server *s, connection *c, const uint8_t *lacks, const uint32_t size)
{
    const purr_game *g = s->game;
    uint32_t delta_size;
    uint8_t asset_pack[32];
    assets_of(g, asset_pack);
    const bool assets = memcmp(asset_pack, c->asset_pack, 32) == 0 && memcmp(asset_pack, (uint8_t[32]){0}, 32) != 0;
    uint8_t *delta = g->pack_delta(c->hashed, NULL, lacks, size, assets, &delta_size);
    free_world(g, c->hashed);
    free(c->hashed);
    c->hashed = NULL;
    send_world(s, c, SEND_WORLD, delta, delta_size, NULL);
}

// The whole projections that wait (connection.whole_wanted) are prepared, the one that has waited longest first,
// until the update has read WHOLE_UPDATE_MOST of them: the rest wait for the next one. Called where each kind was
// prepared before it waited its turn: after an update's packets (a player that wants its world, what one lacks of a
// hash offer), after its repairs are read (a repair that comes to the player's world again, or to the hash offer) and
// after its sending (a player too far behind for the ticks kept).
static void prepare_wanted(purr_server *s)
{
    if (!s->whole_waiting || s->over) return;
    const purr_engine *const engine = purr_engine_of(s->game);
    const purr_jobs *const loops = engine->loops_enter(s->desc.jobs); // A whole projection is read on the pool (client_state)
    while (s->whole_waiting && s->whole_work < WHOLE_UPDATE_MOST) {
        connection *c = NULL;
        for (uint32_t i = 0; i < s->players; i++) {
            connection *o = &s->connections[i];
            if (o->used && o->whole_wanted && (!c || o->whole_asked < c->whole_asked)) c = o;
        }
        if (!c) { // (None is left: a connection's wait goes with it, so this isn't reached)
            s->whole_waiting = 0;
            break;
        }
        const uint8_t kind = c->whole_wanted;
        const uint32_t tick = c->whole_tick;
        uint8_t *lacks = c->whole_lacks;
        const uint32_t lacks_size = c->whole_lacks_size;
        c->whole_lacks = NULL;
        unwant_whole(s, c);
        if (kind == WHOLE_WORLD) {
            start_snapshot_on(s, c, &s->whole_work);
        } else if (kind == WHOLE_OFFER) {
            // The repair it waited for, unless it has the tick since or something else is on its way to it; where
            // its ends aren't kept any more, its world again
            const bool wanted = tick > c->frame_ack && tick <= s->tick && !c->sending && !c->making;
            const void *world, *base;
            purr_event_log events = {0};
            if (wanted && repair_ends(s, c, tick, &world, &base, NULL, NULL, &events)) {
                offer_client_repair_on(s, c, tick, world, base, events, &s->whole_work);
            } else if (wanted) {
                start_snapshot_on(s, c, &s->whole_work);
            }
        } else if (c->sending && c->snapshot_kind == SEND_CLIENT_HASHES && c->whole_lacks_number == c->snapshot_number) {
            send_client_lacking_on(s, c, lacks, lacks_size, &s->whole_work);
        }
        free(lacks);
    }
    engine->loops_leave(loops);
}

static void stop_upload(connection *c)
{
    free(c->upload);
    free(c->upload_have);
    c->upload = NULL;
    c->upload_have = NULL;
    c->upload_number = 0;
    c->upload_had = 0;
}

static void stop_download(connection *c)
{
    free(c->download_sent);
    c->download_sent = NULL;
    c->download_number = 0;
}

#include "session_early_host.h"

static void free_connection(purr_server *s, connection *c)
{
    stop_sending(s, c);
    stop_upload(c);
    stop_download(c);
    free(c->inputs);
    free(c->input_tick);
    free(c->input_size);
    free(c->input_arrived);
    free(c->frame_sent);
    free(c->said_marks);
    for (uint32_t i = 0; c->client_frames && i < s->w.history; i++) {
        free(c->client_frames[i].data);
        purr_event_log_free(&c->client_frames[i].events);
    }
    free(c->client_frames);
    free(c->said_run);
    purr_skipped_free(&c->skipped);
    free_world(s->game, c->verified_world);
    free(c->verified_world);
    free_commands(&c->commands);
    share_free(&c->share);
    free(c->hears);
    early_sent_free(c);
    early_stale(s);
    memset(c, 0, sizeof *c);
}

// What the machine at a connection has of the big commands is that machine's client's: when another client is
// there (the player left, and whoever plays from this place next is one; a HELLO with its cookie took the
// connection over, and a HELLO is a client's first word), the server knows nothing of what it has. The download on
// its way stops, and the player's place among those who have each published command is empty, so the next client
// is sent what it needs from the lowest number. (A place left as it was, the next client was never sent a command
// the last had said it had, and the tick that named it stopped its world until it was sent the world again.)
static void forget_downloads_of(purr_server *s, connection *c)
{
    const uint32_t player = (uint32_t)(c - s->connections);
    stop_download(c);
    for (uint32_t i = 0; i < s->published_count; i++) {
        purr_players_remove(&s->published[i].acked, player);
        purr_players_remove(&s->published[i].who, player); // (Whoever has the place next was not asked about)
    }
}

static void free_published(purr_server *s)
{
    for (uint32_t i = 0; i < s->published_count; i++) free(s->published[i].data);
    s->published_count = 0;
}

static published *published_by_number(purr_server *s, const uint32_t number)
{
    for (uint32_t i = 0; i < s->published_count; i++) {
        if (s->published[i].number == number) return &s->published[i];
    }
    return NULL;
}

// Whether player `player`, connected by `c`, needs the published command: one
// not in a tick yet, or in a tick from the world it was sent on, whose frame
// it's sent. Where the match hides state only those it goes to do.
static bool needs_published(const connection *c, const uint32_t player, const published *p)
{
    if (p->chosen && !purr_players_has(&p->who, player)) return false;
    return !p->dispatched || p->tick >= c->snapshot_tick;
}

// Whether the published command is the player's own last upload, whose
// bytes it still has: told its number, it says it has the download
static bool own_upload(const connection *c, const uint32_t player, const published *p)
{
    return p->player == player && c->upload_done && p->channel == c->upload_done_channel
        && p->sequence == c->upload_done_sequence;
}

// The published command `c` gets next: the lowest-numbered one it needs and
// hasn't said it has all of, its own among them. A player's downloads go in
// the order of their numbers, one at a time, because a CLIENT says one number
// it has whole, the highest: said of a command that went out of turn, that
// number left the ones under it never acknowledged and never sent (four
// players' big commands in one frame waited on each other for good).
static const published *next_download(const purr_server *s, const connection *c)
{
    const uint32_t player = (uint32_t)(c - s->connections);
    const published *next = NULL;
    for (uint32_t i = 0; i < s->published_count; i++) {
        const published *p = &s->published[i];
        if (p->dead || !needs_published(c, player, p) || purr_players_has(&p->acked, player)) continue;
        if (!next || p->number < next->number) next = p;
    }
    return next;
}

// The download's number of the player's last upload, once it's published
// and its turn has come (next_download): told the number, the player has the
// command whole at once, as it kept the bytes
static uint32_t upload_done_published(const purr_server *s, const connection *c)
{
    const uint32_t player = (uint32_t)(c - s->connections);
    for (uint32_t i = 0; i < s->published_count; i++) {
        const published *p = &s->published[i];
        if (p->dead || !own_upload(c, player, p)) continue; // (A dead one is its place's last player's)
        if (p->chosen && !purr_players_has(&p->who, player)) return 0;
        return purr_players_has(&p->acked, player) || next_download(s, c) == p ? p->number : 0;
    }
    return 0;
}

// A player that was in the match leaves it. One that only said hello never
// joined: its slot is as it was, and a cookie made for it stops working, as
// it was sent wherever the hello said.
static void drop_connection(purr_server *s, connection *c)
{
    const uint32_t player = (uint32_t)(c - s->connections);
    if (c->greeted) {
        add_event(s, EVENT_LEAVE, player);
        s->away_since[player] = s->now > 0.0 ? s->now : 1e-9;
    } else if (c->new_player) {
        s->cookies[player] = s->digests[player] = 0;
    }
    forget_downloads_of(s, c);
    free_connection(s, c);
}

// Whether its players take the match over when it goes (see purr_session_take_over).
static bool hands_over(const purr_server *s)
{
    // (Not a game with a store: what it keeps, and the answers on their way, are the hosting machine's)
    return !s->game->client_state && !s->game->stored && s->game->host_migration && s->room_key[0] && s->room_code[0];
}

static void send_bye(purr_server *s, const uint32_t transport, const purr_address to, const uint64_t cookie,
                     const uint32_t nonce)
{
    uint8_t data[20];
    purr_writer w = {data, sizeof data, 0, false, false};
    authenticated_header(&w, MSG_BYE, cookie, nonce);
    purr_write_u8(&w, s->ended ? BYE_ENDED : hands_over(s) ? BYE_HANDOVER : BYE_LEFT);
    send_packet(&s->desc.transports[transport], to, &w, &s->traffic);
}

// Whether a player is still to get the last tick of a match that ended: what it came to is in that one, for the winner
// screen of a player on another machine too. One who was still joining sees nothing of it.
static bool lacks_ending(const purr_server *s, const connection *c)
{
    return c->used && !c->local && c->greeted && !c->welcoming && c->frame_ack < s->tick;
}

// Whether a match that ended goes on for a moment, sending what it sent before, till each player has the last tick or
// ENDING_WAIT is over. This machine's own player waits with them, as the server goes when it does (purr_session_update).
static bool ending(purr_server *s)
{
    if (!s->ended) return false;
    if (!s->ending) {
        s->ending = true;
        s->ended_at = s->now;
    }
    if (s->now - s->ended_at >= ENDING_WAIT) return false;
    for (uint32_t i = 0; i < s->players; i++) {
        if (lacks_ending(s, &s->connections[i])) return true;
    }
    return false;
}

// A kick's or a ban's goodbye, with its message
static void send_sent_away(purr_server *s, const uint32_t transport, const purr_address to, const uint64_t cookie,
                           const uint32_t nonce, const bool banned, const char *message)
{
    uint8_t data[20u + PURR_MESSAGE_BYTES];
    purr_writer w = {data, sizeof data, 0, false, false};
    authenticated_header(&w, MSG_BYE, cookie, nonce);
    purr_write_u8(&w, banned ? BYE_BANNED : BYE_KICKED);
    uint32_t n = 0;
    while (n < PURR_MESSAGE_BYTES - 1u && message[n]) n++;
    purr_write_u8(&w, (uint8_t)n);
    purr_write_bytes(&w, message, n);
    send_packet(&s->desc.transports[transport], to, &w, &s->traffic);
}

static void send_kicked(purr_server *s, const kicked *k)
{
    send_sent_away(s, k->transport, k->address, k->cookie, k->nonce, k->banned, k->message);
}

// The banned slot a HELLO with `cookie` (whose digest is `digest`) and the
// trusted `identity` (zero: anonymous) is, or -1: the cookie's, or with an
// identity host, the account's, which a new cookie doesn't get past.
static int32_t banned_slot(const purr_server *s, const uint64_t cookie, const uint64_t digest, const uint8_t identity[32])
{
    const uint8_t anonymous[32] = {0};
    const bool known = s->desc.identity && memcmp(identity, anonymous, 32) != 0;
    for (uint32_t i = 0; i < s->players; i++) {
        if (!purr_players_has(&s->banned, i)) continue;
        if (cookie && s->digests[i] == digest) return (int32_t)i;
        if (known && memcmp(identity, s->identities[i], 32) == 0) return (int32_t)i;
    }
    return -1;
}

// A refusal (FIXED_*): for REFUSE_OTHER_GAME, with what this server's simulation is made of, in no more than the
// `answered` bytes of the HELLO it answers, and only the part every build reads alike to a HELLO of another protocol
static void refuse(purr_server *s, const uint32_t transport, const purr_address to, const uint32_t nonce,
                    const uint8_t reason, const uint32_t answered, const bool other_protocol)
{
    uint8_t data[PURR_NET_MTU_LEAST];
    purr_writer w = {data, sizeof data, 0, false, false};
    header(&w, MSG_REFUSE);
    purr_write_u32(&w, nonce);
    purr_write_u8(&w, reason);
    if (reason == REFUSE_OTHER_GAME) {
        const uint32_t most = answered < sizeof data ? answered : (uint32_t)sizeof data;
        if (most > w.size) w.size += purr_simulation_parts_write(s->game, data + w.size, most - w.size, other_protocol);
        bool again = false;
        for (uint32_t i = 0; i < REFUSED_KEPT; i++) again |= s->refused_nonces[i] == nonce;
        if (!again) {
            s->refused_nonces[s->refused_builds % REFUSED_KEPT] = nonce;
            s->refused_builds++;
        }
    }
    send_packet(&s->desc.transports[transport], to, &w, &s->traffic);
}

// A HELLO of another protocol, which this server can't read but for what stays where it is (FIXED_*): refused as
// another game's, with what every build reads alike of this one's parts
static void on_other_protocol(purr_server *s, const uint32_t transport, const purr_address from, const uint8_t *data,
                              const uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    if (size < FIXED_HELLO || purr_read_u16(&r) != MAGIC || data[2] == PROTOCOL || data[3] != MSG_HELLO || s->ended) return;
    r.at = FIXED_HELLO_NONCE;
    const uint32_t nonce = purr_read_u32(&r);
    if (!r.failed) refuse(s, transport, from, nonce, REFUSE_OTHER_GAME, size, true);
}

static connection *find_connection(purr_server *s, const uint32_t transport, const purr_address from)
{
    for (uint32_t i = 0; i < s->players; i++) {
        connection *c = &s->connections[i];
        if (c->used && c->transport == transport && purr_address_equal(c->address, from)) return c;
    }
    return NULL;
}

static void on_hello(purr_server *s, const uint32_t transport, const purr_address from, purr_reader *r)
{
    const uint64_t game = purr_read_u64(r);
    const uint8_t *simulation = purr_read_bytes(r, 32);
    const uint32_t nonce = purr_read_u32(r);
    const uint16_t their_time = purr_read_u16(r);
    const uint64_t cookie = purr_read_u64(r);
    const uint8_t flags = purr_read_u8(r);
    const uint8_t *asset_pack = purr_read_bytes(r, 32);
    const uint16_t carries = purr_read_u16(r); // The longest datagram its network carries
    if (r->failed || r->at != r->size || (flags & ~(HELLO_KNEW_KICK | HELLO_HAS_WORLD | HELLO_CAN_START))
        || carries < PURR_NET_MTU_LEAST) return;
    // What its datagrams may be: the lesser of that and what this server's network carries
    const uint32_t ours = limit_of(&s->desc.transports[transport]);
    const uint32_t limit = carries < ours ? carries : ours;
    if (s->ended) {
        send_bye(s, transport, from, cookie, nonce);
        return;
    }
    uint8_t identity[32] = {0};
    const uint8_t anonymous[32] = {0};
    const uint64_t digest = cookie_digest(cookie);
    // Another build's is told so before anyone is asked who it is
    const bool other_game = memcmp(purr_game_simulation(s->game), anonymous, 32) == 0
        ? game != s->game->hash : memcmp(simulation, purr_game_simulation(s->game), 32) != 0;
    int32_t banned = banned_slot(s, cookie, digest, identity); // By its cookie: nor is a banned one
    if (s->desc.identity && !other_game && banned < 0) {
        const purr_identity known = s->desc.identity(s->desc.identity_user, transport, from, identity);
        if (known == PURR_IDENTITY_WAITING) {
            uint8_t data[16];
            purr_writer w = {data, sizeof data, 0, false, false};
            header(&w, MSG_WAIT);
            purr_write_u32(&w, nonce);
            send_packet(&s->desc.transports[transport], from, &w, &s->traffic);
            return;
        }
        if (known != PURR_IDENTITY_KNOWN) {
            refuse(s, transport, from, nonce, REFUSE_DENIED, r->size, false);
            return;
        }
        for (uint32_t i = 0; cookie && i < s->players; i++) {
            if (s->digests[i] != digest || memcmp(identity, s->identities[i], 32) == 0) continue;
            if (s->desc.local_first && transport == 0) {
                // A verified host resumes over its private loopback by cookie without a second check.
                memcpy(identity, s->identities[i], 32);
                continue;
            }
            if (memcmp(s->identities[i], anonymous, 32) == 0) { // Of the match it went on from: the account it has here
                memcpy(s->identities[i], identity, 32);
                continue;
            }
            refuse(s, transport, from, nonce, REFUSE_DENIED, r->size, false);
            return;
        }
        banned = banned_slot(s, cookie, digest, identity);
    }
    // Banned: told so, whatever else it says, open or closed
    if (banned >= 0) {
        send_sent_away(s, transport, from, cookie, nonce, true, s->ban_messages[banned]);
        return;
    }
    connection *c = find_connection(s, transport, from);
    // A source address alone cannot replace a live or pending connection.
    // A trusted admission identity can still resume its own account without a cookie.
    if (c && cookie != s->cookies[c - s->connections]
        && !(s->desc.identity && memcmp(identity, anonymous, 32) != 0
             && memcmp(identity, s->identities[c - s->connections], 32) == 0)) return;
    for (uint32_t i = 0; i < s->players; i++) {
        kicked *k = &s->kicks[i];
        if (!k->used) continue;
        const bool here = k->transport == transport && purr_address_equal(k->address, from);
        const bool same = cookie && k->cookie == cookie;
        if (same && (flags & HELLO_KNEW_KICK)) {
            k->used = false; // Back, knowing: a kick isn't a ban
        } else if (same || (here && k->nonce == nonce)) {
            // It didn't hear: told again, wherever it is now
            k->transport = transport;
            k->address = from;
            k->nonce = nonce;
            send_kicked(s, k);
            return;
        } else if (here) {
            k->used = false; // That machine trying again, without a cookie: someone new
        }
    }
    if (c && c->nonce == nonce) return; // It's being welcomed already
    if (other_game) {
        // A player of this match whose edits came in a moment before this server's (purr_session_carry): the next
        // one takes it, and it asks until then, which isn't silence
        if (c && s->sharing && cookie == s->cookies[c - s->connections]) {
            c->last_heard = s->now;
            return;
        }
        if (c) drop_connection(s, c);
        refuse(s, transport, from, nonce, REFUSE_OTHER_GAME, r->size, false);
        return;
    }
    // Its cookie's digest: the player's, from this server or the one it went on from
    int32_t player = -1;
    for (uint32_t i = 0; cookie && i < s->players; i++) {
        if (s->digests[i] == digest) player = (int32_t)i;
    }
    if (s->desc.identity && memcmp(identity, anonymous, 32) != 0) {
        for (uint32_t i = 0; i < s->players; i++) {
            if (s->digests[i] && memcmp(identity, s->identities[i], 32) == 0) player = (int32_t)i;
        }
    }
    // A verified account can recover a slot without its old cookie. Never install a caller-chosen cookie.
    if (player >= 0 && !s->cookies[player] && digest == s->digests[player]) s->cookies[player] = cookie;
    if (c && (int32_t)(c - s->connections) != player) drop_connection(s, c); // The same machine, starting over

    // The player is still here, on another connection: this one takes over,
    // as if nothing happened, from the world as it is now, once it writes back.
    if (player >= 0 && s->connections[player].used) {
        c = &s->connections[player];
        // A remote login cannot replace the machine running the match.
        if (c->local && transport != 0) {
            refuse(s, transport, from, nonce, REFUSE_DENIED, r->size, false);
            return;
        }
        const bool was_greeted = c->greeted;
        // Tell the old endpoint before replacing its address and nonce. A kick record would
        // also exclude the replacement, which inherits this player's cookie.
        if (was_greeted && s->desc.identity && memcmp(identity, anonymous, 32) != 0
            && (c->transport != transport || !purr_address_equal(c->address, from))) {
            send_sent_away(s, c->transport, c->address, s->cookies[player], c->nonce, false,
                           "Your account joined this match from another connection.");
        }
        stop_sending(s, c);
        if (limit != c->limit) { // Its parts are another length from here: no tick half sent goes on
            memset(c->frame_sent, 0, s->w.history * sizeof *c->frame_sent);
            c->limit = limit;
            c->part = limit - PART_ROOM;
        }
        // A HELLO is a client's first word, and that client has no part of a big command, up or down, whatever
        // the one before it at this connection had (a player who left and joined again before its goodbye came,
        // a program started again): its uploads count from one again, and its downloads from the lowest it needs
        stop_upload(c);
        c->upload_done = 0;
        c->upload_done_acked = 0;
        c->upload_done_acked_pub = 0;
        forget_downloads_of(s, c);
        c->repair_pending = 0;
        c->repair_gap = c->repair_streamed = 0;
        c->transport = transport;
        c->address = from;
        c->nonce = nonce;
        c->last_heard = s->now;
        c->their_time = their_time;
        c->their_arrived = s->arrived;
        c->local = s->desc.local_first && transport == 0;
        for (uint32_t i = 0; i < s->w.inputs; i++) c->input_tick[i] = UINT32_MAX;
        early_met(s, c);
        c->newest_input = s->tick;
        c->sent_input = false;
        c->waited_known = false;
        c->waited_acked_valid = false;
        if (c->said_marks) memset(c->said_marks, 0, SAID_KEPT * sizeof *c->said_marks);
        c->has_world = (flags & HELLO_HAS_WORLD) != 0;
        c->can_start = (flags & HELLO_CAN_START) != 0;
        memcpy(c->asset_pack, asset_pack, 32);
        // One that had joined stays joined; one that hadn't still has to write back
        c->greeted = was_greeted;
        c->welcoming = true;
        return;
    }
    // A closed match takes only the players in it: those of the world it went on from too
    const bool in_world = player >= 0
                       && (purr_players_has(&s->present, (uint32_t)player) || purr_players_has(&s->joining, (uint32_t)player)
                           || purr_players_has(&s->admitted, (uint32_t)player));
    if (s->closed && !(s->desc.local_first && transport == 0) && !in_world) {
        refuse(s, transport, from, nonce, REFUSE_CLOSED, r->size, false);
        return;
    }
    // This machine's player goes on as who they were in a match saved with nobody's cookie: the first of its players
    for (uint32_t i = 0; player < 0 && s->desc.saved && s->desc.local_first && transport == 0 && i < s->players; i++) {
        if (purr_players_has(&s->present, i) && !s->connections[i].used && !s->digests[i]) player = (int32_t)i;
    }
    // A player coming back gets their slot; a new one a slot never used, or
    // failing that, the one away the longest, whose cookie stops working.
    for (uint32_t i = 0; player < 0 && i < s->players; i++) {
        if (!s->connections[i].used && s->digests[i] == 0) player = (int32_t)i;
    }
    if (player < 0) {
        for (uint32_t i = 0; i < s->players; i++) {
            if (s->connections[i].used || purr_players_has(&s->present, i) || purr_players_has(&s->joining, i)
                || purr_players_has(&s->admitted, i)) continue; // In the world, or on their way to it
            if (purr_players_has(&s->banned, i)) continue; // Kept for whoever's banned
            if (player < 0 || s->away_since[i] < s->away_since[player]) player = (int32_t)i;
        }
        if (player >= 0) { // Given away
            s->cookies[player] = s->digests[player] = 0;
            s->kicks[player].used = false;
            purr_players_add(&s->replaced, (uint32_t)player);
        }
    }
    if (player < 0) {
        refuse(s, transport, from, nonce, REFUSE_FULL, r->size, false);
        return;
    }
    const bool new_player = s->digests[player] == 0;
    if (!s->cookies[player]) {
        memcpy(s->identities[player], identity, 32);
        // Fixed-length secret-prefix SHA-256: knowing one cookie does not reveal
        // the secret or let its owner calculate another player's next cookie.
        do {
            const uint64_t count = ++s->cookie_count;
            uint8_t digest_bytes[32];
            purr_sha256 hash;
            purr_sha256_init(&hash);
            purr_sha256_add(&hash, s->cookie_key, sizeof s->cookie_key);
            purr_sha256_add(&hash, &count, sizeof count);
            purr_sha256_end(&hash, digest_bytes);
            memcpy(&s->cookies[player], digest_bytes, sizeof s->cookies[player]);
        } while (s->cookies[player] == 0);
        s->digests[player] = cookie_digest(s->cookies[player]);
    }
    c = &s->connections[player];
    const uint32_t bytes = s->game->max_input_bytes ? s->game->max_input_bytes : 1u;
    *c = (connection){.used = true, .transport = transport, .address = from, .nonce = nonce, .last_heard = s->now,
                      .their_time = their_time, .their_arrived = s->arrived, .new_player = new_player, .welcoming = true,
                      .has_world = (flags & HELLO_HAS_WORLD) != 0, .can_start = (flags & HELLO_CAN_START) != 0,
                      .frame_copies = (uint8_t)FRAME_COPIES_MOST, .limit = limit, .part = limit - PART_ROOM};
    memcpy(c->asset_pack, asset_pack, 32);
    c->local = s->desc.local_first && transport == 0;
    c->inputs = malloc((size_t)(s->w.inputs + 1u) * bytes);
    c->input_tick = malloc(s->w.inputs * sizeof *c->input_tick);
    c->input_size = calloc(s->w.inputs, sizeof *c->input_size);
    c->input_arrived = calloc(s->w.inputs, sizeof *c->input_arrived);
    c->frame_sent = calloc(s->w.history, sizeof *c->frame_sent);
    c->said_marks = calloc(SAID_KEPT, sizeof *c->said_marks);
    if (s->game->client_state) c->client_frames = calloc(s->w.history, sizeof *c->client_frames);
    if (!c->inputs || !c->input_tick || !c->input_size || !c->input_arrived || !c->frame_sent || !c->said_marks
        || (s->game->client_state && !c->client_frames)) {
        free_connection(s, c);
        if (new_player) s->cookies[player] = s->digests[player] = 0;
        refuse(s, transport, from, nonce, REFUSE_FULL, r->size, false);
        return;
    }
    for (uint32_t i = 0; i < s->w.inputs; i++) c->input_tick[i] = UINT32_MAX;
    early_met(s, c);
    c->newest_input = s->tick;
    c->sent_input = false;
    c->waited_known = false;
    // It's welcomed every update until it writes back, and joins the match then (greet)
}

// Its first word after its hello, so it is where it said: it joins the match,
// and the match starts with its first player.
static void greet(purr_server *s, connection *c)
{
    const uint32_t player = (uint32_t)(c - s->connections);
    c->greeted = true;
    c->new_player = false;
    s->away_since[player] = 0.0;
    const purr_transport *on = &s->desc.transports[c->transport];
    number_player(s, player, c->local ? s->desc.local_number : on->number ? on->number(on->self, c->address) : 0u,
               purr_players_has(&s->present, player));
    if (!purr_players_has(&s->present, player)) add_event(s, EVENT_JOIN, player);
    else purr_players_remove(&s->replaced, player); // It's in the world already, as itself
    purr_players_remove(&s->present, player);
    purr_players_remove(&s->joining, player);
    if (!s->started) { // The first player: the match starts with them
        s->started = true;
        s->clock_start = s->now;
        s->clock_base = s->tick;
    }
}

// What a CLIENT says of the ticks it has: every one before `frame_ack`, and of
// the FRAMES_SAID from it on, those with a bit in `mask`. Its newest CLIENT's
// mask is the one kept (they come in any order), or that of one that has more
// ticks in a row.
static void frames_had(const purr_server *s, connection *c, const uint32_t frame_ack, const uint64_t mask, const bool newest)
{
    if (frame_ack > s->tick || frame_ack < c->frame_ack) return;
    if (frame_ack > c->frame_ack) {
        c->frame_ack = frame_ack;
        c->frame_mask = mask;
    } else if (newest) {
        c->frame_mask = mask;
    }
}

// A player that turned down the world it was sent, as its own is fine: it was thought to be too far behind while nothing it
// sent came. The ticks from the last it has go to it again, if they're all kept. Taken to have the world's tick, it was
// sent none before that one, and stood still until it was sent a world again, four seconds later.
// False: they aren't, so it needs a world after all, newer than what it ran on its own. Until then it would be sent the
// ticks after a world it doesn't have, and stand still.
static bool resume_ticks(const purr_server *s, connection *c, const uint32_t frame_ack, const uint64_t mask)
{
    if (s->game->client_state || frame_ack >= c->frame_ack) return true;
    if (s->tick - frame_ack >= s->w.history) return false;
    for (uint32_t tick = frame_ack; tick < c->frame_ack; tick++) {
        const stored_frame *f = &s->frames[tick % s->w.history];
        if (f->tick != tick || !f->size) return false;
    }
    c->frame_ack = frame_ack;
    c->frame_mask = mask;
    return true;
}

// How many datagrams in a row a tick has to go in for it to be lost in all of
// them no more than once in FRAME_LOST_ONE_IN, where `lost` of `sent` are.
// `twice`: the last of them may be without what came early (early_brief), and
// needs the datagram that had that too: with those two to lose instead of one,
// that's too often, unless it goes once more
static uint8_t copies_for(const uint32_t lost, const uint32_t sent, bool *twice)
{
    const double share = sent ? (double)(lost < sent ? lost : sent) / (double)sent : 0.0;
    uint32_t copies = 1;
    double all = share; // The share of ticks lost in every one of `copies` datagrams
    while (copies < FRAME_COPIES || (all * FRAME_LOST_ONE_IN > 1.0 && copies < FRAME_COPIES_MOST)) {
        all *= share;
        copies++;
    }
    *twice = 2.0 * all * FRAME_LOST_ONE_IN > 1.0 && copies < FRAME_COPIES_MOST;
    return (uint8_t)copies;
}

// A CLIENT, its newest, says it has read `read` SERVERs so far (a count that
// wraps), the last of them the one that said `echo`. Of the SERVERs sent
// between the update its CLIENT before echoed and this one, those it didn't
// count were lost, or come yet, out of order: one that comes makes the next
// CLIENT count more than were sent, and is taken back. LOSS_SERVERS at a
// time, ticks go in as many datagrams as their share lost takes; and in more
// at once where what's lost of the last LOSS_SOON or fewer (but for the last
// CLIENT's, which may come yet) already takes more, as when a network turns
// bad. One lost alone says nothing of how many are, and the ticks it had are in
// another one too, so it changes nothing. Whatever a peer says, that's between
// FRAME_COPIES and FRAME_COPIES_MOST.
static const said_mark *find_said_mark(const connection *c, const uint16_t echo)
{
    if (!c->said_marks) return NULL;
    for (uint32_t i = 0; i < SAID_KEPT; i++) {
        const uint32_t idx = (c->said_next - 1u - i) % SAID_KEPT;
        if (c->said_marks[idx].used && c->said_marks[idx].said == echo) return &c->said_marks[idx];
    }
    return NULL;
}

static void servers_read(connection *c, const uint16_t echo, const uint8_t read)
{
    const said_mark *mark = find_said_mark(c, echo);
    if (!mark) return; // Of an update too long ago, or of none
    if (!c->loss_known) {
        c->loss_known = true;
        c->loss_at = mark->sent;
        c->loss_read = read;
        return;
    }
    const uint32_t sent = mark->sent - c->loss_at;
    if (sent == 0 || sent > UINT32_MAX / 2u) return; // No later update than the last CLIENT echoed
    const uint32_t had = (uint8_t)(read - c->loss_read);
    c->loss_at = mark->sent;
    c->loss_read = read;
    // What the CLIENT before left lost, less what this one read beyond what was sent since, stands as lost
    const uint32_t back = had > sent ? had - sent : 0u;
    c->loss_fresh = c->loss_fresh > back ? c->loss_fresh - back : 0u;
    c->loss_lost += c->loss_fresh;
    c->soon_lost += c->loss_fresh;
    c->loss_fresh = sent > had ? sent - had : 0u;
    c->loss_sent += sent;
    c->soon_sent += sent;
    if (c->loss_sent >= LOSS_SERVERS) {
        c->frame_copies = copies_for(c->loss_lost, c->loss_sent, &c->early_twice);
        c->loss_sent = c->loss_lost = 0;
        c->loss_counted = true;
        if (c->frame_copies <= FRAME_COPIES) c->copies_most = 0; // Counted, and none to speak of lost (chunk_copies_for)
    }
    bool twice = false;
    const uint8_t soon = c->soon_lost > 1u ? copies_for(c->soon_lost, LOSS_SOON, &twice) : (uint8_t)FRAME_COPIES;
    if (soon >= c->frame_copies) c->early_twice = twice || (soon == c->frame_copies && c->early_twice);
    if (soon > c->frame_copies) c->frame_copies = soon;
    if (c->soon_sent >= LOSS_SOON) c->soon_sent = c->soon_lost = 0;
}

// Whether nothing at all has come from a player for longer than its packets, one a tick, are apart. A slow match's are
// further apart than SILENT_SECONDS.
static bool gone_quiet(const purr_server *s, const connection *c)
{
    const double apart = 3.0 / (double)s->desc.tick_rate;
    return s->now - c->last_heard > (apart > SILENT_SECONDS ? apart : SILENT_SECONDS);
}


static void on_client(purr_server *s, connection *c, purr_reader *r)
{
    const uint16_t their_time = purr_read_u16(r);
    const uint16_t echo = purr_read_u16(r);
    const uint8_t cflags = purr_read_u8(r);
    const uint8_t flags = (cflags & CLIENT_PKT_EXT) ? purr_read_u8(r) : 0u;
    const uint8_t *asset_pack = flags & CLIENT_ASSETS ? purr_read_bytes(r, 32) : NULL;
    // What it has of what's being sent (see send_client)
    uint32_t chunk_number = 0;
    uint32_t chunk_ack = 0;
    uint32_t chunk_words = 0;
    uint64_t chunk_mask[CHUNK_WORDS] = {0};
    if (cflags & CLIENT_PKT_CHUNK) {
        chunk_number = purr_read_varint(r);
        const uint32_t have = chunk_number ? purr_read_varint(r) : 0u;
        chunk_ack = !chunk_number ? 0u : have == 0 ? UINT32_MAX : have - 1u;
        chunk_words = chunk_number && have ? purr_read_u8(r) : 0u;
        if (chunk_words > CHUNK_WORDS) return;
        for (uint32_t i = 0; i < chunk_words; i++) chunk_mask[i] = purr_read_u64(r);
    }
    const said_mark *echo_mark = echo ? find_said_mark(c, echo) : NULL;
    uint32_t frame_ack = 0;
    if (cflags & CLIENT_PKT_VERIFIED_SAME) {
        if (!echo_mark || !echo_mark->echo_ok) return;
        frame_ack = echo_mark->tick;
    } else {
        frame_ack = purr_read_varint(r);
    }
    const uint64_t frame_mask = (cflags & CLIENT_PKT_MASK) ? purr_read_varint64(r) : 0u;
    const uint8_t servers = purr_read_u8(r); // SERVERs it has read so far
    if ((flags & CLIENT_REPAIR) && frame_ack == UINT32_MAX) return;
    const uint32_t repair_tick = flags & CLIENT_REPAIR ? frame_ack + 1u : 0u;
    const uint8_t rows = flags & CLIENT_REPAIR ? purr_read_u8(r) : 0u;
    if (rows > ROWS_MOST) return;
    const uint8_t own_head = flags & CLIENT_REPAIR ? purr_read_u8(r) : OWN_NONE;
    const uint8_t own_run_said = own_head <= OWN_SAID ? own_head : OWN_FOLLOWS;
    said_run run;
    if (own_run_said == OWN_FOLLOWS) {
        if (own_head & 0x80u) return;
        const uint32_t groups_code = own_head & OWN_GROUPS_MASK;
        if (groups_code < 2u || groups_code > 10u) return;
        const uint32_t groups_log2 = groups_code - 2u;
        if ((1u << groups_log2) > PURR_CLIENT_GROUPS_MOST) return;
        run.from = frame_ack;
        const uint32_t past = (own_head & OWN_MULTI_TICK) ? purr_read_varint(r) : 0u;
        if (r->failed || ((own_head & OWN_MULTI_TICK) && !past) || past >= OWN_TICKS
            || past > UINT32_MAX - repair_tick) return;
        run.to = repair_tick + past;
        const uint32_t ticks = past + 1u;
        uint32_t jmask = 0;
        if (own_head & OWN_HAS_JOURNALS) {
            jmask = purr_read_varint(r);
            if (r->failed || !jmask || (ticks < 32u && (jmask >> ticks) != 0u)) return;
        }
        for (uint32_t i = 0; i < OWN_TICKS; i++) {
            if (i < ticks && ((jmask >> i) & 1u)) {
                run.journals[i] = purr_read_u32(r);
                if (r->failed || !run.journals[i]) return;
            } else {
                run.journals[i] = 0u;
            }
        }
        run.sums.count = 1u << groups_log2;
        if (own_head & OWN_SPARSE_SUMS) {
            const uint32_t mask_bytes = (run.sums.count + 7u) / 8u;
            const uint8_t *mask = purr_read_bytes(r, mask_bytes);
            if (!mask) return;
            if (run.sums.count < 8u && (mask[0] >> run.sums.count) != 0u) return;
            for (uint32_t i = 0; i < PURR_CLIENT_GROUPS_MOST; i++) {
                if (i < run.sums.count && ((mask[i >> 3] >> (i & 7u)) & 1u)) {
                    run.sums.of[i] = purr_read_u16(r);
                    if (r->failed || !run.sums.of[i]) return;
                } else {
                    run.sums.of[i] = 0u;
                }
            }
        } else {
            for (uint32_t i = 0; i < PURR_CLIENT_GROUPS_MOST; i++)
                run.sums.of[i] = i < run.sums.count ? purr_read_u16(r) : 0u;
        }
        if (r->failed || !s->game->client_changes) return;
    }
    uint32_t lacks_number = 0;
    uint32_t lacks_size = 0;
    const uint8_t *lacks = NULL;
    if (flags & CLIENT_LACKS) {
        lacks_number = purr_read_varint(r);
        lacks_size = purr_read_varint(r);
        lacks = purr_read_bytes(r, lacks_size);
    }
    // What it has of the big command or shard message on its way down (see
    // send_client), in a game with commands or shards: its number (0: none),
    // then 0 for all of it, or the chunks it has from the first, plus one, and
    // which it has after those
    uint32_t download_number = 0;
    uint32_t download_ack = 0;
    uint64_t download_mask = 0;
    if (cflags & CLIENT_PKT_DOWNLOAD) {
        if (!s->game->command && !takes_messages(s->game)) return;
        download_number = purr_read_varint(r);
        const uint32_t has = download_number ? purr_read_varint(r) : 0u;
        download_ack = !download_number ? 0u : has == 0 ? UINT32_MAX : has - 1u;
        download_mask = download_number && has ? purr_read_u64(r) : 0u;
    }
    const uint32_t input_code = (cflags >> CLIENT_PKT_INPUTS_SHIFT) & 3u;
    const bool input_delta = (cflags & CLIENT_PKT_INPUT_DELTA) != 0;
    const uint32_t input_count = input_code == 3u ? (uint32_t)purr_read_u8(r)
                               : (input_code == 0u && input_delta) ? 3u : input_code;
    const uint32_t first_input = input_count ? frame_ack + purr_read_varint(r) : frame_ack;
    if (r->failed || frame_ack > s->tick || first_input < frame_ack
        || input_count > UINT32_MAX - first_input || (input_delta && input_count == 0)
        || (flags & ~(CLIENT_WANTS_WORLD | CLIENT_HAS_WORLD | CLIENT_LACKS | CLIENT_CAN_START | CLIENT_ASSETS
                      | CLIENT_REPAIR | CLIENT_REPAIR_STREAM | CLIENT_JOURNALS))) return;
    const purr_game *g = s->game;
    const uint32_t max = g->max_input_bytes;
    const bool packed = packed_client_inputs(g);
    const bool deltas = g->read_input && g->read_input_delta;
    uint8_t *previous = s->scratch;
    uint8_t *current = s->scratch + g->input_size;
    uint8_t *whole = current + g->input_size;
    uint32_t input_sizes[UINT8_MAX];
    purr_writer *staged = &s->received_inputs;
    staged->size = 0;
    staged->overflow = false;
    staged->grows = true;
    if (input_count && packed) {
        if (input_delta) {
            if (!echo_mark || !echo_mark->echo_ok || !echo_mark->has_newest || echo_mark->newest_input == 0) return;
            const uint32_t base_tick = echo_mark->newest_input - 1u;
            const uint32_t base_slot = base_tick % s->w.inputs;
            if (c->input_tick[base_slot] != base_tick) return;
            if (!g->read_input(c->inputs + (size_t)base_slot * max, c->input_size[base_slot], previous)) return;
        }
        purr_bits ib = {(uint8_t *)(r->data + r->at), r->size - r->at, 0, false};
        for (uint32_t i = 0; i < input_count; i++) {
            if (i == 0 && !input_delta) g->read_input_bits(&ib, current);
            else g->read_input_delta_bits(&ib, previous, current);
            if (ib.overflow) return;
            const uint32_t n = g->write_input(current, whole, max);
            if (!n || n > max || n > UINT16_MAX) return;
            input_sizes[i] = n;
            purr_write_bytes(staged, whole, n);
            if (staged->overflow) return;
            uint8_t *swap = previous;
            previous = current;
            current = swap;
        }
        const uint32_t consumed = (ib.bit + 7u) / 8u;
        if (ib.overflow || r->at + consumed != r->size) return;
        r->at += consumed;
    } else {
        if (input_delta) return;
        for (uint32_t i = 0; i < input_count; i++) {
            const uint32_t size = purr_read_varint(r);
            const uint8_t *bytes = purr_read_bytes(r, size);
            if (!bytes || !size || size > max || !g->read_input || !g->write_input) return;
            if (!(deltas && i ? g->read_input_delta(bytes, size, previous, current) : g->read_input(bytes, size, current))) return;
            const uint32_t n = g->write_input(current, whole, max);
            if (!n || n > max || n > UINT16_MAX) return;
            input_sizes[i] = n;
            purr_write_bytes(staged, whole, n);
            if (staged->overflow) return;
            uint8_t *swap = previous;
            previous = current;
            current = swap;
        }
    }
    if (r->failed || r->at != r->size) return;
    if (download_number && download_ack == UINT32_MAX) {
        // It has all of it, and of every one before it: they go to a player in the order of their numbers
        // (next_download), and it says a number whole only while it has no part of another, which is what lets
        // the one number stand for them all. The one on its way is among them where the player was told its own
        // command's number while the rest of a dead one was still coming.
        const uint32_t player = (uint32_t)(c - s->connections);
        for (uint32_t i = 0; i < s->published_count; i++) {
            if (s->published[i].number <= download_number) purr_players_add(&s->published[i].acked, player);
        }
        const published *going = c->download_number ? published_by_number(s, c->download_number) : NULL;
        if (going && purr_players_has(&going->acked, player)) stop_download(c);
    } else if (download_number && c->download_number == download_number) {
        const published *p = published_by_number(s, download_number);
        if (p) {
            if (download_ack > c->download_ack) {
                const uint32_t chunks = chunks_of(p->size, c->part);
                c->download_ack = download_ack < chunks ? download_ack : chunks;
            }
            if (download_ack == c->download_ack) c->download_mask = download_mask;
        }
    }
    // Whether it wants the world goes by the newest it sent: an older one can come late
    const bool newest = (int16_t)(uint16_t)(their_time - c->their_time) >= 0;
    const bool wants = (flags & CLIENT_WANTS_WORLD) != 0;
    if (gone_quiet(s, c)) c->heard_from = s->tick;
    c->last_heard = s->now;
    if (newest) {
        if (asset_pack) memcpy(c->asset_pack, asset_pack, 32);
        c->journals_whole = (flags & CLIENT_JOURNALS) != 0;
        c->their_time = their_time;
        c->their_arrived = s->arrived;
    }
    // (It doesn't say it again at once, so one that came late is as good while it's of the world its newest confirmed,
    // which is looked at as it's used)
    if (own_run_said == OWN_FOLLOWS && (newest || !c->said_run || c->said_run->from < run.from)) {
        if (!c->said_run) c->said_run = purr_alloc_zeroed(1, sizeof *c->said_run);
        *c->said_run = run;
    }
    // Ignore a repeated echo (e.g. while a repair sends no WELCOME or SERVER) so stale timestamps don't inflate RTT.
    if (echo && echo != c->rtt_echo) {
        c->rtt_ms = millis_since(s->now, echo);
        c->rtt_echo = echo;
    }
    // What its newest CLIENT echoes, which says the ticks it has too (frames_had): never a time the server didn't say
    if (echo && newest && c->said_any && (int16_t)(uint16_t)(c->said - echo) >= 0
        && (!c->heard_any || (int16_t)(uint16_t)(echo - c->heard_said) > 0)) {
        c->heard_said = echo;
        c->heard_any = true;
        servers_read(c, echo, servers);
    }
    if (echo_mark && newest) {
        if (echo_mark->upload_done && echo_mark->upload_done == c->upload_done) {
            c->upload_done_acked = echo_mark->upload_done;
            c->upload_done_acked_pub = echo_mark->upload_pub;
        }
        if (echo_mark->has_waited && c->waited_known && echo_mark->waited == c->waited) {
            c->waited_acked = echo_mark->waited;
            c->waited_acked_valid = true;
        }
    }
    if (c->welcoming) c->view_start = s->tick;
    c->welcoming = false;
    if (!c->greeted) greet(s, c);
    events_had(s, c, frame_ack);

    if (s->game->client_state && frame_ack <= s->tick
        && (frame_ack > c->snapshot_tick || (chunk_number == c->snapshot_number && chunk_ack == UINT32_MAX))
        && (!(c->verified_world || c->verified_kept) || frame_ack > c->verified_tick)) {
        const void *known = server_world_at(s, frame_ack);
        if (known && frame_ack < s->tick) { // A kept tick's world, which stays as it is: copied only as it goes
            if (c->verified_world) {
                free_world(s->game, c->verified_world);
                free(c->verified_world);
                c->verified_world = NULL;
            }
            c->verified_kept = true;
            c->verified_tick = frame_ack;
            c->has_world = true;
        } else if (known) { // The server's own world, which the next tick changes
            if (!c->verified_world) c->verified_world = purr_alloc_zeroed(1, s->game->world_size);
            s->game->copy_world(c->verified_world, known);
            if (s->game->freeze_world) s->game->freeze_world(c->verified_world);
            c->verified_kept = false;
            c->verified_tick = frame_ack;
            c->has_world = true;
        }
    }
    if (s->game->client_state) frames_had(s, c, frame_ack, frame_mask, newest);

    // Whether it had heard of what it's being sent when it wrote this: it echoes the time of a WELCOME that named
    // the transfer, or of something said after one
    if (newest && c->sending && echo && c->welcomed_number == c->snapshot_number
        && (int16_t)(uint16_t)(echo - c->welcomed_said) >= 0) c->welcome_heard = true;
    const bool was_sending = c->sending;
    if (newest && wants && !repair_tick && (c->snapshot_kind == SEND_CLIENT_HASHES || c->snapshot_kind == SEND_CLIENT_PATCH)) {
        stop_sending(s, c);
        want_whole(s, c, WHOLE_WORLD); // Its comparison was discarded by reload or timeline replacement.
    }
    if (c->sending) {
        if (chunk_number == c->snapshot_number) { // About what's being sent, not something older
            if (chunk_ack > c->chunk_ack) c->chunk_ack = chunk_ack < c->chunk_count ? chunk_ack : c->chunk_count;
            // What it has past the first it lacks, whichever CLIENT said so: a chunk it has it keeps
            for (uint32_t i = 0; chunk_ack != UINT32_MAX && c->chunk_had && i < chunk_words * 64u; i++) {
                if (!(chunk_mask[i >> 6] >> (i & 63u) & 1u) || chunk_ack >= c->chunk_count
                    || i >= c->chunk_count - chunk_ack - 1u) continue;
                c->chunk_had[chunk_ack + 1u + i] = 1;
                if (chunk_ack + 2u + i > c->chunk_top) c->chunk_top = chunk_ack + 2u + i;
            }
        }
        if (c->snapshot_kind == SEND_HASHES && lacks && lacks_number == c->snapshot_number) {
            send_lacking(s, c, lacks, lacks_size);
        } else if (c->snapshot_kind == SEND_CLIENT_HASHES && lacks && lacks_number == c->snapshot_number) {
            want_client_lacking(s, c, lacks, lacks_size);
        } else if ((c->snapshot_kind != SEND_HASHES && c->snapshot_kind != SEND_CLIENT_HASHES && c->chunk_ack >= c->chunk_count
                    && (c->chunk_count || chunk_number == c->snapshot_number)) // An empty one once it said it had it (mirrors)
                   // Its world again is one it may not have asked for (it fell too far behind, a reload): what it
                   // wrote before it heard of it says nothing about it, and stopping on that left it with neither
                   // the world nor the ticks before it, for good
                   || (newest && !wants && (!c->sending_world || c->welcome_heard))
                   // It had that repair already, sent twice as two of its CLIENTs came the other way round, and went on
                   // past its tick: it takes nothing of this one (on_chunk), which left the next it asks for unanswered
                   || (c->snapshot_kind >= SEND_CLIENT_REPAIR && frame_ack >= c->snapshot_tick)) {
            const bool refused = c->sending_world && c->chunk_ack < c->chunk_count;
            stop_sending(s, c); // It has the world, or one that needs nothing: ticks from here
            if (refused && !resume_ticks(s, c, frame_ack, frame_mask)) want_whole(s, c, WHOLE_WORLD);
        }
    }
    if (s->game->client_state && repair_tick && newest) {
        c->repair_rows = rows;
        const said_run *own = own_run_said != OWN_NONE && c->said_run && c->said_run->from == c->frame_ack ? c->said_run : NULL;
        if (repair_tick == c->frame_ack + 1u && repair_tick <= s->tick && own_run_said != OWN_NONE) {
            // Against its own run, once it's known: it goes to the tick that goes to, so no stream has to catch up with
            // the ticks since. That's where the server was likely to be by now, so it may be a tick or two from there
            const bool soon = own && (s->ended || own->to <= s->tick || own->to - s->tick <= s->desc.tick_rate / 4u);
            if (soon && !c->sending && !c->whole_wanted) {
                c->repair_pending = own->to;
                c->repair_pending_stream = false;
                c->repair_pending_own = true;
            }
        } else if (repair_tick == c->frame_ack + 1u && repair_tick <= s->tick) {
            if (!(flags & CLIENT_REPAIR_STREAM) && repair_tick != c->repair_requested) {
                c->repair_burst = s->now - c->repair_last <= 1.0 ? c->repair_burst + 1u : 1u;
                c->repair_requested = repair_tick;
                if (c->repair_burst >= 2u) {
                    if (s->now >= c->repair_stream_until) c->repair_gap = repair_gap_after(s, c);
                    c->repair_stream_until = s->now + 1.0;
                }
            }
            // Stream requests are recent evidence too. A failed periodic
            // prediction probe must not restart at an old exact endpoint.
            c->repair_last = s->now;
            // (Not while a whole projection waits for it either: it's as good as being sent one)
            if (!c->sending && !c->whole_wanted) {
                c->repair_pending = repair_tick;
                c->repair_pending_own = false;
                c->repair_pending_stream = (flags & CLIENT_REPAIR_STREAM) || s->now < c->repair_stream_until;
            }
        }
    } else if (!was_sending && newest && wants) {
        c->has_world = (flags & CLIENT_HAS_WORLD) != 0;
        c->can_start = (flags & CLIENT_CAN_START) != 0;
        want_whole(s, c, WHOLE_WORLD); // Its world went wrong, or never came: sent again
    } else if (!was_sending) {
        frames_had(s, c, frame_ack, frame_mask, newest);
    }

    // Commit only the completely validated packet's canonical inputs.
    uint32_t input_at = 0;
    for (uint32_t i = 0; i < input_count; i++) {
        const uint32_t n = input_sizes[i];
        const uint8_t *bytes = staged->data + input_at;
        input_at += n;
        const uint32_t t = first_input + i;
        if (t >= s->tick && t - s->tick >= s->w.inputs) continue; // A future claim cannot set arrival lead.
        if (!c->sent_input || t + 1u > c->newest_sent) c->newest_sent = t + 1u; // Whenever it came: it's what the player has got to
        c->sent_input = true;
        if (t < s->tick || t - s->tick >= s->w.inputs) continue; // Late, or much too early
        const uint32_t slot = t % s->w.inputs;
        const bool first = c->input_tick[slot] != t;
        if (first) c->input_arrived[slot] = s->arrived; // As it first came: it's sent until the server says it has it
        else if (c->input_size[slot] != n || memcmp(c->inputs + (size_t)slot * max, bytes, n) != 0) early_changed(s, c, t);
        c->input_tick[slot] = t;
        c->input_size[slot] = (uint16_t)n;
        memcpy(c->inputs + (size_t)slot * max, bytes, n);
        if (first) early_came(s, c, t);
        if (t + 1u > c->newest_input) c->newest_input = t + 1u;
    }
}

// Separate from sampled inputs: a command that arrives after its original
// frame still needs a turn. The connection supplies its sender and attempt,
// and the world supplies the last dispatched sequence.
// Takes a command that came whole, in a datagram or as an upload, into the
// player's queue: once its bytes decode, its channel (the bytes' own) has
// room, and the world hasn't applied its sequence, nor the queue got it
// already. `data` is to free(): the queue's if it's taken.
static void take_command(purr_server *s, connection *c, const uint32_t sequence, uint8_t *data, const uint32_t size)
{
    const purr_game *g = s->game;
    const purr_player_id sender = purr_player_from_index((int32_t)(c - s->connections));
    uint32_t channel = 0;
    if (!g->check_command(data, size, &channel)
        || (channel == PURR_COMMAND_UNORDERED ? !g->command_applied : channel >= purr_game_command_channels(g))
        || (!c->local && g->host_command && g->host_command(data, size))) {
        free(data);
        return;
    }
    const uint32_t previous = channel == PURR_COMMAND_UNORDERED ? 0u : g->command_sequence(s->world, sender, channel);
    if (!sequence_pending(channel, sequence, previous) || command_done(g, s->world, sender, channel, sequence)
        || queued(&c->commands, channel, sequence)) {
        free(data);
        return;
    }
    (void)append_owned(&c->commands, channel, sequence, data, size);
}

// Separate from sampled inputs: a command that arrives after its original
// frame still needs a turn. The connection supplies its sender and attempt,
// and the world supplies the last dispatched sequence.
static void on_command(purr_server *s, connection *c, purr_reader *r)
{
    const purr_game *g = s->game;
    const uint32_t sequence = purr_read_varint(r);
    const uint32_t size = purr_read_varint(r);
    if (r->failed || !c->greeted || !g->command || !g->command_sequence || !g->check_command
        || !size || size > PURR_COMMAND_BYTES) return;
    const uint8_t *data = purr_read_bytes(r, size);
    if (!data || r->at != r->size) return;
    uint8_t *copy = malloc(size);
    if (!copy) return;
    memcpy(copy, data, size);
    take_command(s, c, sequence, copy, size);
}

// A chunk of a command too big for a datagram. The player sends one upload
// at a time: a new number replaces one on its way, and one that came whole
// is acknowledged, by its number, until the next.
static void on_upload(purr_server *s, connection *c, purr_reader *r)
{
    const purr_game *g = s->game;
    const uint32_t number = purr_read_varint(r);
    const uint32_t sequence = purr_read_varint(r);
    const uint32_t size = purr_read_varint(r);
    const uint32_t index = purr_read_varint(r);
    const uint16_t bytes = purr_read_u16(r);
    const uint8_t *data = purr_read_bytes(r, bytes);
    if (r->failed || !data || r->at != r->size || !c->greeted || !g->command
        || !g->command_sequence || !g->check_command || !number || size <= command_whole(c->limit)
        || size > PURR_COMMAND_LIMIT || number == c->upload_done) return;
    const uint32_t part = c->part;
    const uint32_t chunks = chunks_of(size, part);
    if (index >= chunks || (uint32_t)index * part + bytes > size
        || bytes != (size - index * part < part ? size - index * part : part)) return;
    if (number != c->upload_number) {
        stop_upload(c);
        c->upload = malloc(size);
        c->upload_have = calloc(chunks, 1);
        if (!c->upload || !c->upload_have) {
            stop_upload(c);
            return;
        }
        c->upload_number = number;
        c->upload_sequence = sequence;
        c->upload_size = size;
        c->upload_chunks = chunks;
    }
    if (size != c->upload_size || sequence != c->upload_sequence) return;
    if (c->upload_have[index]) return;
    memcpy(c->upload + (size_t)index * part, data, bytes);
    c->upload_have[index] = 1;
    if (++c->upload_had < c->upload_chunks) return;
    // Whole: the queue's now, or dropped; either way it's done, so the
    // player stops sending it
    uint8_t *whole = c->upload;
    c->upload = NULL;
    c->upload_done = number;
    c->upload_done_sequence = c->upload_sequence;
    c->upload_done_channel = 0;
    if (!g->check_command(whole, c->upload_size, &c->upload_done_channel)) c->upload_done_channel = 0;
    take_command(s, c, c->upload_sequence, whole, c->upload_size);
    stop_upload(c);
}

// The types of packets a player's machine hears from now on: how many, and each
static void on_packet_types(purr_server *s, connection *c, purr_reader *r)
{
    uint32_t types[PURR_PACKET_TYPES];
    const uint32_t count = purr_read_u8(r);
    if (!c->greeted || s->ended || count > PURR_PACKET_TYPES) return;
    for (uint32_t i = 0; i < count; i++) types[i] = purr_read_u32(r);
    if (r->failed || r->at != r->size) return;
    if (count && !c->hears) c->hears = malloc(sizeof types);
    c->hear_count = c->hears ? count : 0u;
    if (c->hear_count) memcpy(c->hears, types, count * sizeof *types);
    c->hears_until = s->now + PACKETS_HEARD_FOR;
}

static void pass_to(purr_server *s, const uint32_t from, const uint32_t player, const uint32_t type, const uint8_t *bytes,
                    const uint32_t size)
{
    const connection *to = &s->connections[player];
    if (player == from || !to->used || !to->greeted || to->hears_until <= s->now
        || !packet_heard(to->hears, to->hear_count, type)) return;
    uint8_t data[PURR_NET_MTU];
    purr_writer w = {data, sizeof data, 0, false, false};
    authenticated_header(&w, MSG_PACKET, s->cookies[player], to->nonce);
    purr_write_varint(&w, from + 1u);
    purr_write_u32(&w, type);
    purr_write_bytes(&w, bytes, size);
    send_packet(&s->desc.transports[to->transport], to->address, &w, &s->traffic);
}

// A packet as its sender wrote it: its type, how many players it's for (0: everyone), each by index, and what it says.
// False, and `r` where it was, for what isn't one.
static bool packet_whole(const purr_server *s, purr_reader *r)
{
    purr_reader all = *r;
    purr_read_u32(&all);
    const uint32_t count = purr_read_varint(&all);
    if (all.failed || count > all.size - all.at) return false;
    for (uint32_t i = 0; i < count; i++) if (purr_read_varint(&all) >= s->players) return false;
    return !all.failed && all.size - all.at <= PURR_PACKET_BYTES;
}

// ...to those of this server's players who hear it, once to each however often it names them
static void pass_packet(purr_server *s, const uint32_t from, purr_reader *r)
{
    const uint32_t type = purr_read_u32(r), count = purr_read_varint(r);
    purr_reader named = *r;
    for (uint32_t i = 0; i < count; i++) purr_read_varint(r);
    const uint8_t *bytes = r->data + r->at;
    const uint32_t size = r->size - r->at;
    if (!count) for (uint32_t i = 0; i < s->players; i++) pass_to(s, from, i, type, bytes, size);
    if (count) s->packets_named++;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t player = purr_read_varint(&named);
        if (s->connections[player].packet_had == s->packets_named) continue;
        s->connections[player].packet_had = s->packets_named;
        pass_to(s, from, player, type, bytes, size);
    }
}

static void on_packet(purr_server *s, connection *c, purr_reader *r)
{
    if (!c->greeted || s->ended || !packet_whole(s, r)) return;
    if (packet_credit_now(&c->packets, s->now, PACKETS_PASSED_PER_SECOND, PACKETS_PASSED_BURST) < 1.0) return;
    c->packets.left -= 1.0;
    const uint32_t from = (uint32_t)(c - s->connections), size = r->size - r->at;
    // The match's other servers have players of theirs to pass it to (purr_server_carry_packets)
    if (s->carries && s->carried.size + 4u + 5u + size <= PACKETS_CARRIED_BYTES) {
        uint32_t from_bytes = 1u;
        for (uint32_t v = from; v >= 0x80u; v >>= 7) from_bytes++;
        s->carried.grows = true;
        purr_write_u32(&s->carried, from_bytes + size);
        purr_write_varint(&s->carried, from);
        purr_write_bytes(&s->carried, r->data + r->at, size);
        if (s->carried.overflow) purr_out_of_memory();
    }
    pass_packet(s, from, r);
}

void purr_server_carry_packets(purr_server *s, const bool on)
{
    s->carries = on;
    if (!on) s->carried.size = 0;
}

const uint8_t *purr_server_carried_packets(purr_server *s, uint32_t *size)
{
    *size = s->carried.size;
    s->carried.size = 0; // Its bytes stay until the next packet comes
    return s->carried.data;
}

bool purr_server_hand_packets(purr_server *s, const uint8_t *data, const uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    while (r.at < r.size) {
        const uint32_t n = purr_read_u32(&r);
        purr_reader one = {purr_read_bytes(&r, n), n, 0, false};
        if (r.failed) return false;
        const uint32_t from = purr_read_varint(&one);
        if (one.failed || from >= s->players || !packet_whole(s, &one)) return false;
        if (!s->ended) pass_packet(s, from, &one);
    }
    return true;
}

// The tools' messages (share_stream.h), either way: what has come to the sender, and a chunk where there is one
static void on_share(share_stream *share, purr_reader *r, const uint32_t most)
{
    const uint32_t had = purr_read_u32(r), first = purr_read_u32(r);
    const uint64_t mask = purr_read_u64(r);
    if (r->failed) return;
    share_acked(share, had, first, mask);
    if (r->at == r->size) return;
    share_chunk c = {.number = purr_read_u32(r)};
    c.size = purr_read_u32(r);
    c.index = purr_read_u32(r);
    c.part = purr_read_u16(r);
    c.data = r->data + r->at;
    c.bytes = r->size - r->at;
    if (!r->failed) share_came(share, &c, most);
}

// What `share` says in the datagram begun in `w`: false for nothing
static bool write_share(share_stream *share, purr_writer *w, const uint32_t limit, const double now, const double again)
{
    share_chunk c;
    if (!share_next(share, limit - w->size - SHARE_HEADER, now, again, &c)) return false;
    purr_write_u32(w, share->had);
    purr_write_u32(w, share->chunk_first);
    purr_write_u64(w, share_mask(share));
    if (c.number) {
        purr_write_u32(w, c.number);
        purr_write_u32(w, c.size);
        purr_write_u32(w, c.index);
        purr_write_u16(w, c.part);
        purr_write_bytes(w, c.data, c.bytes);
    }
    return true;
}

static void send_share(share_stream *share, const purr_transport *t, const purr_address to, const uint64_t cookie,
                       const uint32_t limit, const uint32_t rtt_ms, const bool reliable, const double now, traffic *counted)
{
    for (uint32_t i = 0; i < SHARE_PER_UPDATE; i++) {
        uint8_t data[PURR_NET_MTU];
        purr_writer w = {data, limit, 0, false, false};
        authenticated_header(&w, MSG_SHARE, cookie, share->nonce);
        if (!write_share(share, &w, limit, now, resend_after(rtt_ms, reliable))) return;
        send_packet(t, to, &w, counted);
    }
}

static void server_receive(purr_server *s, const uint32_t transport)
{
    const purr_transport *t = &s->desc.transports[transport];
    if (!t->receive) return;
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    uint32_t size;
    while ((size = t->receive(t->self, &from, data, sizeof data)) > 0) {
        if (from.kind != PURR_ADDRESS_LOOPBACK) s->traffic.received += size;
        s->arrived = arrived_of(t, s->now);
        purr_reader r = {data, size, 0, false};
        uint8_t says;
        const uint8_t type = read_header(&r, &says);
        if (type == MSG_HELLO) {
            on_hello(s, transport, from, &r);
            continue;
        }
        if (!type) {
            on_other_protocol(s, transport, from, data, size);
            continue;
        }
        if (type != MSG_CLIENT && type != MSG_COMMAND && type != MSG_UPLOAD && type != MSG_PACKET_TYPES
            && type != MSG_PACKET && type != MSG_SHARE && type != MSG_BYE) continue;
        const uint64_t tag = purr_read_u64(&r);
        if (r.failed) continue;
        connection *c = find_connection(s, transport, from);
        if (!c && type == MSG_CLIENT) { // A player it kicked, who didn't hear: told again
            for (uint32_t i = 0; i < s->players; i++) {
                const kicked *k = &s->kicks[i];
                if (k->used && k->transport == transport && purr_address_equal(k->address, from)
                    && tag == session_tag(k->cookie, k->nonce)) send_kicked(s, k);
            }
        }
        const uint64_t cookie = c ? s->cookies[c - s->connections] : 0u;
        if (!c || !cookie || tag != session_tag(cookie, c->nonce)) continue;
        if (type == MSG_CLIENT) {
            c->far_reliable = (says & HEADER_RELIABLE_BIT) != 0;
            c->hears_confirmed = (says & HEADER_CONFIRMED_BIT) != 0;
            on_client(s, c, &r);
        } else if (type == MSG_COMMAND) on_command(s, c, &r);
        else if (type == MSG_UPLOAD) on_upload(s, c, &r);
        else if (type == MSG_PACKET_TYPES) on_packet_types(s, c, &r);
        else if (type == MSG_PACKET) on_packet(s, c, &r);
        else if (type == MSG_SHARE) {
            if (s->sharing && c->greeted && !c->local) on_share(share_of(&c->share, c->nonce), &r, PURR_SHARE_ANSWER_BYTES);
        } else if (type == MSG_BYE && r.at == r.size) drop_connection(s, c);
    }
}

// A slot's new input in a frame, after its size: as what differs from the
// slot's input as the world keeps it, which every machine has before that
// tick, when the game packs inputs that way, else whole (`packed`).
static void put_input(purr_server *s, purr_writer *w, const uint32_t slot, const void *input, const uint8_t *packed,
                      uint32_t size)
{
    const purr_game *g = s->game;
    if (g->write_input_delta && g->world_input) {
        uint8_t *delta = s->scratch + g->input_size;
        g->world_input(s->world, slot, s->scratch);
        size = g->write_input_delta(input, s->scratch, delta, g->max_input_bytes);
        packed = delta;
    }
    purr_write_varint(w, size);
    purr_write_bytes(w, packed, size);
}

// Twice the ticks kept, each where it goes in the bigger ring, with what each
// player was sent of it. False, changing nothing, without the memory.
static bool grow_history(purr_server *s)
{
    const uint32_t old = s->w.history;
    const uint32_t grown = old * 2u;
    stored_frame *frames = calloc(grown, sizeof *frames);
    sent_mark **marks = calloc(s->players, sizeof *marks);
    stored_frame **client_frames = s->game->client_state ? calloc(s->players, sizeof *client_frames) : NULL;
    bool ok = frames != NULL && marks != NULL && (!s->game->client_state || client_frames);
    for (uint32_t p = 0; ok && p < s->players; p++) {
        if (!s->connections[p].used) continue;
        marks[p] = calloc(grown, sizeof *marks[p]);
        ok = marks[p] != NULL;
        if (ok && client_frames) {
            client_frames[p] = calloc(grown, sizeof *client_frames[p]);
            ok = client_frames[p] != NULL;
        }
    }
    if (!ok) {
        free(frames);
        for (uint32_t p = 0; marks && p < s->players; p++) free(marks[p]);
        for (uint32_t p = 0; client_frames && p < s->players; p++) free(client_frames[p]);
        free(client_frames);
        free(marks);
        return false;
    }
    for (uint32_t i = 0; i < old; i++) {
        if (s->frames[i].size) frames[s->frames[i].tick % grown] = s->frames[i];
        else free(s->frames[i].data);
    }
    for (uint32_t p = 0; p < s->players; p++) {
        connection *c = &s->connections[p];
        if (!c->used) continue;
        for (uint32_t i = 0; i < old; i++) {
            if (c->frame_sent[i].at > 0.0) marks[p][c->frame_sent[i].tick % grown] = c->frame_sent[i];
            if (client_frames && c->client_frames) {
                if (c->client_frames[i].size) client_frames[p][c->client_frames[i].tick % grown] = c->client_frames[i];
                else free(c->client_frames[i].data);
            }
        }
        if (client_frames) {
            free(c->client_frames);
            c->client_frames = client_frames[p];
        }
        free(c->frame_sent);
        c->frame_sent = marks[p];
    }
    free(marks);
    free(client_frames);
    free(s->frames);
    s->frames = frames;
    s->w.history = grown;
    return true;
}

// The ticks kept are a ring, which the tick about to be stored would go round
// onto the oldest. While a player who was sent the world still needs that
// one, the ring grows instead: a world that took longer to send than the
// ticks kept would otherwise be sent again and again, never caught up with.
static void keep_needed(purr_server *s, const uint32_t tick)
{
    const stored_frame *oldest = &s->frames[tick % s->w.history];
    if (!oldest->size) return;
    for (uint32_t p = 0; p < s->players; p++) {
        const connection *c = &s->connections[p];
        if (c->used && c->catching_up && oldest->tick >= c->frame_ack) {
            // Up to a point: a player that can't catch up in that long would
            // have the server keep ticks for it without end
            const uint32_t most = windows_for(s->desc.tick_rate).history * HISTORY_MOST;
            if (s->w.history < most && grow_history(s)) return;
            // Without the room, players catching up get the world again instead
            for (uint32_t q = 0; q < s->players; q++) s->connections[q].catching_up = false;
            return;
        }
    }
}

// The next published's place, the list grown if it's full; NULL out of memory
static published *publish_place(purr_server *s)
{
    if (s->published_count == s->published_room) {
        const uint32_t room = s->published_room * 2u;
        published *grown = realloc(s->published, (size_t)room * sizeof *grown);
        if (!grown) return NULL;
        s->published = grown;
        s->published_room = room;
    }
    return &s->published[s->published_count];
}

// A big command's turn has come: it's sent to every player in the match
// before it goes in a tick, so it's published, under a number, and the
// pending command remembers which. With PUBLISHED_MOST of players' already,
// nothing is published: it waits. Shard messages aren't counted: they're the
// orchestrator's, and a busy border has one or more every tick, which a
// fixed number would hold up for as long as published ones are kept.
// `who`: the players it goes to, or NULL for all of them.
static void publish_command(purr_server *s, const uint32_t player, pending_command *cmd, const purr_player_set *who)
{
    if (cmd->published) return;
    uint32_t players = 0;
    for (uint32_t i = 0; i < s->published_count; i++) players += s->published[i].player != PUBLISHED_SHARD;
    if (players >= PUBLISHED_MOST || !publish_place(s)) return;
    uint8_t *copy = malloc(cmd->size);
    if (!copy) return;
    memcpy(copy, cmd->data, cmd->size);
    const uint32_t number = ++s->next_published;
    s->published[s->published_count++] = (published){number, player, cmd->channel, cmd->sequence, cmd->size, copy, false, 0, {0}, false,
                                                     who != NULL, who ? *who : (purr_player_set){0}, s->now};
    cmd->published = number;
}

// Whether every player in the match has the published command (its sender
// too, who keeps its bytes and says so once told its number): those who are
// being sent a world, or catching up with one, get it with the ticks they
// lack, and don't hold it up
static bool everyone_has(const purr_server *s, const published *p)
{
    for (uint32_t i = 0; i < s->players; i++) {
        const connection *c = &s->connections[i];
        if (!c->used || !c->greeted || c->sending || c->catching_up || mirrors(s, c)) continue;
        if (p->chosen && !purr_players_has(&p->who, i)) continue;
        if (!purr_players_has(&p->acked, i)) return false;
    }
    return true;
}

// Whether a shard message that's a download can go in a tick: every player has it, or has had the time that sending it
// takes and SHARD_WAITS_SECONDS. Nothing another region sent is applied before it, and what was on its way here is on
// no region meanwhile, for everyone. One player far away or gone silent holds that up no longer: they run the tick
// once they have it, late and alone.
static bool message_had(const purr_server *s, const published *p)
{
    if (everyone_has(s, p)) return true;
    if (!s->game->shards) return false;
    const double sending = (double)p->size / SHARD_BYTES_PER_TICK / (double)s->desc.tick_rate;
    return s->now - p->at > sending + SHARD_WAITS_SECONDS;
}

// Published commands nobody can need any more: in a tick whose frame has
// gone (frames are kept for the history, and longer for a player catching
// up: keep_needed), or from a player who left before it was dispatched.
// One that is on its way to a player is kept until that player has the rest
// of it, and started for nobody else meanwhile (`dead`): a player left with a
// part of a command says in every CLIENT which chunks of it it has, in the
// place of the number it has whole, so nothing sent after it would ever be
// acknowledged (a player who left with a big command half sent to the
// others stopped every big command after it).
static void forget_published(purr_server *s)
{
    for (uint32_t i = 0; i < s->published_count; i++) {
        published *p = &s->published[i];
        const bool stale = p->dead ? true
                         : p->dispatched ? s->tick - p->tick > s->w.history * HISTORY_MOST
                         : p->player == PUBLISHED_SHARD ? false
                                                        : !s->connections[p->player].used || !s->connections[p->player].greeted;
        if (!stale) continue;
        bool going = false;
        for (uint32_t k = 0; k < s->players && !going; k++) {
            going = s->connections[k].used && s->connections[k].download_number == p->number;
        }
        if (going) {
            p->dead = true;
            continue;
        }
        free(p->data);
        s->published[i--] = s->published[--s->published_count];
    }
}

// Private effects are absent from recipient frames, but a server journal
// must retain them. These buffers belong only to this tick's journal record.
typedef struct private_journal {
    purr_writer commands, shards, downloads;
    uint32_t command_count, shard_count, download_count;
    uint32_t packed_inputs_at; // Nonzero when the journal adds bytes after otherwise trailing packed inputs
} private_journal;

static void journal_payload(private_journal *j, purr_writer *out, const uint8_t *data, const uint32_t size)
{
    purr_write_varint(out, size);
    if (big_command(size)) {
        const uint32_t number = ++j->download_count;
        purr_write_varint(out, number);
        purr_write_u32(&j->downloads, number);
        purr_write_u32(&j->downloads, size);
        purr_write_bytes(&j->downloads, data, size);
    } else purr_write_bytes(out, data, size);
}

// A tick's commands where the match hides state, kept until its players'
// frames are made: each says those the player runs itself (command_runs), and
// of its own that it doesn't, that they ran. `number` is a big one's download.
typedef struct ran_command {
    uint32_t player, channel, sequence, size;
    uint8_t *data;
    uint32_t number;
} ran_command;

typedef struct ran_commands {
    ran_command items[PURR_COMMANDS_PER_TICK];
    uint32_t count;
} ran_commands;

static void free_ran_commands(ran_commands *ran)
{
    for (uint32_t i = 0; i < ran->count; i++) free(ran->items[i].data);
    ran->count = 0;
}

// Of a big command where the match hides state: the players who run it
// themselves going by the world as it is, which its bytes go to ahead of it.
// False where that's nobody, so it goes in the tick at once.
static bool command_readers(const purr_server *s, const pending_command *cmd, purr_player_set *who)
{
    const purr_game *g = s->game;
    *who = (purr_player_set){0};
    if (!g->command_runs || !s->players) return false;
    purr_player_id *recipients = purr_alloc((size_t)s->players * sizeof *recipients);
    bool *runs = purr_alloc((size_t)s->players * sizeof *runs);
    uint32_t count = 0;
    for (uint32_t i = 0; i < s->players; i++) {
        const connection *c = &s->connections[i];
        if (c->used && c->greeted && !mirrors(s, c)) recipients[count++] = purr_player_from_index((int32_t)i);
    }
    if (count) g->command_runs(s->world, s->world, cmd->data, cmd->size, recipients, count, runs);
    for (uint32_t i = 0; i < count; i++) {
        if (runs[i]) purr_players_add(who, (uint32_t)purr_player_index(recipients[i]));
    }
    free(recipients);
    free(runs);
    return purr_players_any(who);
}

// The machine's own commands into this tick, ahead of the players'. On the wire each is from the slot after the
// players', as the server's input is, with a number no other of the match has.
static uint32_t dispatch_own_commands(purr_server *s, purr_writer *w, private_journal *journal, ran_commands *ran)
{
    const purr_game *g = s->game;
    uint32_t count = 0;
    while (s->own.count && count < PURR_COMMANDS_PER_TICK) {
        pending_command *cmd = &s->own.items[0];
        cmd->sequence = s->tick * PURR_COMMANDS_PER_TICK + count + 1u;
        if (!g->command(s->world, (purr_player_id){0}, cmd->channel, cmd->sequence, cmd->data, cmd->size)) {
            remove_command(&s->own, 0); // Another build's
            continue;
        }
        if (g->client_state) {
            if (journal) {
                purr_write_varint(&journal->commands, s->players);
                purr_write_varint(&journal->commands, cmd->sequence);
                journal_payload(journal, &journal->commands, cmd->data, cmd->size);
                journal->command_count++;
            }
            ran->items[ran->count++] = (ran_command){s->players, cmd->channel, cmd->sequence, cmd->size, cmd->data, 0u};
            cmd->data = NULL; // `ran`'s now
        } else {
            purr_write_varint(w, s->players);
            purr_write_varint(w, cmd->sequence);
            purr_write_varint(w, cmd->size);
            purr_write_bytes(w, cmd->data, cmd->size);
        }
        remove_command(&s->own, 0);
        count++;
    }
    return count;
}

// Commands into this tick, from each player in turn, in the server's order:
// a player's next in a channel, or an unordered one. A big one goes once
// every player it goes to has its bytes (publish_command): the frame names
// its download rather than carrying it. Where the match hides state the
// frame has none, and `ran` has them for each player's own.
static uint32_t dispatch_commands(purr_server *s, purr_writer *w, private_journal *journal, ran_commands *ran)
{
    const purr_game *g = s->game;
    if (!g->command || !g->command_sequence) return 0;
    uint32_t count = dispatch_own_commands(s, w, journal, ran);
    uint32_t examined = 0;
    while (count < PURR_COMMANDS_PER_TICK && examined < s->players) {
        const uint32_t player = s->command_player;
        s->command_player = (player + 1u) % s->players;
        examined++;
        connection *c = &s->connections[player];
        if (!c->used || !c->greeted) continue;
        const purr_player_id sender = purr_player_from_index((int32_t)player);
        for (uint32_t i = 0; i < c->commands.count; i++) {
            pending_command *cmd = &c->commands.items[i];
            if (command_done(g, s->world, sender, cmd->channel, cmd->sequence)) {
                remove_command(&c->commands, i--);
                continue;
            }
            if (cmd->channel != PURR_COMMAND_UNORDERED) {
                const uint32_t previous = g->command_sequence(s->world, sender, cmd->channel);
                if (previous == UINT32_MAX || cmd->sequence != previous + 1u) continue;
            }
            const published *p = NULL;
            if (big_command(cmd->size)) {
                purr_player_set who = {0};
                const bool chosen = g->client_state != NULL;
                if (chosen && !cmd->published && !command_readers(s, cmd, &who)) {
                    p = NULL; // Nobody's but the server's
                } else {
                    publish_command(s, player, cmd, chosen ? &who : NULL);
                    p = cmd->published ? published_by_number(s, cmd->published) : NULL;
                    if (!p || !everyone_has(s, p)) continue;
                }
            }
            if (!g->command(s->world, sender, cmd->channel, cmd->sequence, cmd->data, cmd->size)) {
                remove_command(&c->commands, i);
                break;
            }
            if (g->client_state) {
                // A command goes to the players who see what it's about, once the tick has said who does; the
                // others are told what it did of what they see (store_client_frame).
                if (journal) {
                    purr_write_varint(&journal->commands, player);
                    purr_write_varint(&journal->commands, cmd->sequence);
                    journal_payload(journal, &journal->commands, cmd->data, cmd->size);
                    journal->command_count++;
                }
                if (p) {
                    published *mine = published_by_number(s, p->number);
                    mine->dispatched = true;
                    mine->tick = s->tick;
                    // Whoever hadn't all of it (being sent a world meanwhile) is told what it did instead
                    for (uint32_t k = 0; k < s->players; k++) {
                        if (!purr_players_has(&mine->acked, k)) purr_players_remove(&mine->who, k);
                    }
                }
                ran->items[ran->count++] = (ran_command){player, cmd->channel, cmd->sequence, cmd->size, cmd->data,
                                                         p ? p->number : 0u};
                cmd->data = NULL; // `ran`'s now
                remove_command(&c->commands, i);
                count++;
                examined = 0;
                break;
            }
            purr_write_varint(w, player);
            purr_write_varint(w, cmd->sequence);
            purr_write_varint(w, cmd->size);
            if (p) {
                published *mine = published_by_number(s, p->number);
                mine->dispatched = true;
                mine->tick = s->tick;
                purr_write_varint(w, p->number);
            } else {
                purr_write_bytes(w, cmd->data, cmd->size);
            }
            remove_command(&c->commands, i);
            count++;
            examined = 0;
            break;
        }
    }
    return g->client_state ? 0u : count;
}

static uint32_t message_u32(const injected *m, const uint32_t at)
{
    purr_reader r = {m->data, m->size, at, false};
    return purr_read_u32(&r);
}

// Which messages wait for a later tick: an entity that comes from a shard that's ahead has run the ticks up to the one its
// message says, so it waits until that's the next one here, and what its sender sent after it waits with it. Each system
// runs it once in every tick.
static void hold_early(purr_server *s)
{
    if (!s->game->shards || !s->game->world_tick) return; // (A handmade game's)
    const int32_t tick = s->game->world_tick(s->world);
    uint32_t firsts = 0; // Each sender's first that waits
    for (uint32_t i = 0; i < s->injected_count; i++) {
        injected *m = &s->injected[i];
        m->early = false;
        if (m->data[0] == PURR_STORED_MESSAGE) continue;
        for (uint32_t k = firsts; k && !m->early; k = s->injected[k - 1u].other) {
            m->early = message_u32(&s->injected[k - 1u], 1u) == message_u32(m, 1u);
        }
        if (m->early || m->data[0] != PURR_SHARD_ARRIVE || (int32_t)(message_u32(m, PURR_SHARD_ARRIVE_TICK) - (uint32_t)tick) <= 0) continue;
        m->early = true;
        m->other = firsts;
        firsts = i + 1u;
    }
}

// Shard messages into this tick, in the order the server was handed them,
// each applied to the world before the tick runs (purr_shard_game.receive). Those
// of a split world go in the tick's frame, as many as it has room for. One too
// big for that goes once players have its bytes (message_had), as a big command
// does, and nothing after it goes before it, but for what waits for a later tick. Under
// client_state players are sent none: what they change reaches them as permitted state.
static uint32_t dispatch_injected(purr_server *s, purr_writer *w, private_journal *journal)
{
    const purr_game *g = s->game;
    if (!takes_messages(g) || !s->injected_count) return 0;
    uint32_t count = 0, answers = 0, used = 0, named = 0;
    hold_early(s);
    // What a message asks of the store goes with the coming tick's requests: a match task that came from another
    // shard asks again here what it waits for (shard_world_codegen.inc, purr_shard_take_tasks)
    if (g->stored) purr_engine_of(g)->storage_bind(s->world, &s->storage);
    for (uint32_t i = 0; i < s->injected_count; i++) {
        injected *m = &s->injected[i];
        if (m->early) continue;
        // In the order they came, each kind up to its own number a tick: the store's answers to a game with
        // projections are in no frame (PURR_STORED_PER_TICK)
        const bool answer = g->client_state && m->data[0] == PURR_STORED_MESSAGE;
        if (answer ? answers == PURR_STORED_PER_TICK : count - answers == messages_per_tick(g)) break;
        const uint32_t takes = SHARD_MESSAGE_HEAD + m->size;
        const bool in_frame = message_in_frame(g, m->size);
        // Big ones until the tick has its bytes, so several behind one that waited catch up. The rest goes first in the next
        if (!g->client_state && in_frame
            && ((big_command(m->size) && used >= SHARD_BYTES_PER_TICK) || used + takes > SHARD_MESSAGES_ROOM)) break;
        answers += answer;
        const published *p = NULL;
        if (!in_frame && !g->client_state) {
            if (!m->published && publish_place(s)) {
                uint8_t *copy = malloc(m->size);
                if (!copy) break;
                memcpy(copy, m->data, m->size);
                const uint32_t number = ++s->next_published;
                s->published[s->published_count++] =
                    (published){.number = number, .player = PUBLISHED_SHARD, .channel = UINT32_MAX, .size = m->size, .data = copy, .at = s->now};
                m->published = number;
            }
            p = m->published ? published_by_number(s, m->published) : NULL;
            if (!p || !message_had(s, p) || named == SHARD_DOWNLOADS_PER_TICK) break;
            named++;
        }
        take_message(g, s->world, m->data, m->size);
        if (journal) {
            journal_payload(journal, &journal->shards, m->data, m->size);
            journal->shard_count++;
        }
        if (!g->client_state) {
            purr_write_varint(w, m->size);
            if (p) {
                published *mine = published_by_number(s, p->number);
                mine->dispatched = true;
                mine->tick = s->tick;
                purr_write_varint(w, p->number);
            } else {
                if (big_command(m->size)) purr_write_varint(w, 0u);
                purr_write_bytes(w, m->data, m->size);
                used += takes;
            }
        }
        free(m->data);
        m->data = NULL;
        count++;
    }
    if (g->stored) purr_engine_of(g)->storage_unbind(s->world);
    if (count) {
        uint32_t kept = 0;
        for (uint32_t i = 0; i < s->injected_count; i++) if (s->injected[i].data) s->injected[kept++] = s->injected[i];
        s->injected_count = kept;
    }
    return g->client_state ? 0u : count;
}

// A message for the coming tick, in the order they're given: another shard's, or what a load or a listing found.
// It takes `data` (malloc's), and frees it where it can't.
static bool inject_taken(purr_server *s, uint8_t *data, const uint32_t size)
{
    if (!size || size > PURR_SHARD_MESSAGE_LIMIT) {
        free(data);
        return false;
    }
    if (s->injected_count == s->injected_room) {
        const uint32_t room = s->injected_room ? s->injected_room * 2u : 16u;
        injected *grown = realloc(s->injected, (size_t)room * sizeof *grown);
        if (!grown) {
            free(data);
            return false;
        }
        s->injected = grown;
        s->injected_room = room;
    }
    s->injected[s->injected_count++] = (injected){.data = data, .size = size};
    return true;
}

bool purr_server_inject(purr_server *s, const uint8_t *data, const uint32_t size)
{
    if (!s->game->shards || !size || size > PURR_SHARD_MESSAGE_LIMIT || data[0] == PURR_STORED_MESSAGE) return false;
    uint8_t *copy = malloc(size);
    if (!copy) return false;
    memcpy(copy, data, size);
    return inject_taken(s, copy, size);
}

// What a load or a listing found (purr/storage.h): the coming tick's, or a later one's once that has its fill. A
// build without the store (a reload took it away) has nobody to give it to.
static void stored_answer(void *user, uint8_t *message, const uint32_t size)
{
    purr_server *s = user;
    if (s->game->stored) (void)inject_taken(s, message, size);
    else free(message);
}

// The store's answers that are ready since the last tick took them, in the order they were asked
static void receive_stored(purr_server *s)
{
    if (s->stored.first) (void)purr_storage_receive(&s->stored, stored_answer, s);
}

uint32_t purr_server_injected(const purr_server *s)
{
    // Shard messages alone: what loads of the store found is this shard's own input, not traffic between shards
    uint32_t count = 0;
    for (uint32_t i = 0; i < s->injected_count; i++) count += s->injected[i].data[0] != PURR_STORED_MESSAGE;
    return count;
}

const uint8_t *purr_server_injected_message(const purr_server *s, const uint32_t i, uint32_t *size)
{
    if (i >= s->injected_count) return NULL;
    *size = s->injected[i].size;
    return s->injected[i].data;
}

uint32_t purr_server_drop_injected(purr_server *s, const uint8_t kind)
{
    uint32_t kept = 0, dropped = 0;
    for (uint32_t i = 0; i < s->injected_count; i++) {
        injected *m = &s->injected[i];
        if (m->data[0] != kind) {
            s->injected[kept++] = *m;
            continue;
        }
        // Published for its players already: nobody needs its bytes now, but a player it is on its way to gets
        // the rest of it before it is forgotten, as a leaver's command (forget_published, which frees it)
        published *p = m->published ? published_by_number(s, m->published) : NULL;
        if (p) p->dead = true;
        free(m->data);
        dropped++;
    }
    s->injected_count = kept;
    return dropped;
}

bool purr_server_admit(purr_server *s, const purr_player_id player, const uint64_t cookie)
{
    const int32_t i = purr_player_index(player);
    if (i < 0 || (uint32_t)i >= s->players || !cookie) return false;
    // Another player's, but one who left the world, whose number the root gave away since
    if (s->cookies[i] && s->cookies[i] != cookie
        && (s->connections[i].used || purr_players_has(&s->present, (uint32_t)i) || purr_players_has(&s->admitted, (uint32_t)i))) return false;
    if (!s->connections[i].used) purr_players_remove(&s->replaced, (uint32_t)i); // The world's own player
    s->cookies[i] = cookie;
    s->digests[i] = cookie_digest(cookie);
    purr_players_add(&s->admitted, (uint32_t)i);
    return true;
}

bool purr_server_connected(const purr_server *s, const purr_player_id player)
{
    const int32_t i = purr_player_index(player);
    return i >= 0 && (uint32_t)i < s->players && s->connections[i].used && s->connections[i].greeted;
}

void purr_server_unadmit(purr_server *s, const purr_player_id player)
{
    const int32_t i = purr_player_index(player);
    if (i < 0 || (uint32_t)i >= s->players || !purr_players_has(&s->admitted, (uint32_t)i)) return;
    purr_players_remove(&s->admitted, (uint32_t)i);
    if (!s->connections[i].used && s->away_since[i] == 0.0) s->away_since[i] = s->now > 0.0 ? s->now : 1e-9;
}

uint64_t purr_server_cookie(const purr_server *s, const purr_player_id player)
{
    const int32_t i = purr_player_index(player);
    return i >= 0 && (uint32_t)i < s->players ? s->cookies[i] : 0u;
}

// How long a player's input waited here before its tick ran: from when it
// arrived to now, by its transport's clock, in WAITS. That wait is how much
// later the other players see what this one did than they had to, so the
// player is told, and keeps it short (keep_early). With no input for the tick,
// it's under 0 by a tick for each one missing, the newest it sent being that
// far back, whether that one came in time or not: a player whose inputs all
// come two ticks late is two ticks late, however long that has gone on. Of the
// ticks one update runs, the least is what's told.
//
// A player who isn't heard at all (gone_quiet) is told nothing, and once it is again, the ticks that ran meanwhile
// don't count: what it sent for them is lost, not late, and its clock may be right. Told it was later with each of them, a
// player whose line was gone for a second put its clock a second ahead, and what it did from then on got into the match a
// second later.
//
// A player who has sent no input yet is told nothing: the ticks that run while
// its world is on its way are ticks it couldn't have sampled an input for, and
// counting them as late by as long as the world took had a client that joined
// a big world set its clock that far ahead, for inputs that were never late.
static void note_wait(purr_server *s, connection *c, const uint32_t tick, const bool has)
{
    double wait;
    if (has) wait = clock_of(&s->desc.transports[c->transport], s->now) - c->input_arrived[tick % s->w.inputs];
    else if (!c->sent_input) return;
    else if (c->newest_sent <= tick) {
        if (gone_quiet(s, c)) {
            c->waited_known = c->waited_acked_valid = false;
            return;
        }
        const uint32_t from = c->heard_from > c->newest_sent ? c->heard_from : c->newest_sent;
        wait = from <= tick ? -(double)(tick + 1u - from) / (double)s->desc.tick_rate : 0.0;
    } else return; // A newer one came: this one went missing, which sending earlier doesn't mend
    const double parts = wait * WAITS + 1e-4;
    int32_t waited = parts <= -(double)WAIT_MOST ? -WAIT_MOST : parts >= (double)WAIT_MOST ? WAIT_MOST : (int32_t)parts;
    if ((double)waited > parts) waited--; // Down, under 0 too: never more than it waited
    const int32_t prev = c->waited;
    const bool was_known = c->waited_known;
    if (!c->waited_known || c->waited_update != s->updates || waited < c->waited) c->waited = waited;
    c->waited_known = true;
    c->waited_update = s->updates;
    if (!was_known || c->waited != prev) c->waited_acked_valid = false;
}

// A tick's inputs as they went in, where players get projections: slots * input_size each, or NULL. A player's machine
// passes an input through the game's Sanitize itself, as the server did: it's told what Sanitize made only when
// packing, decoding and sanitizing that again gives the same bytes, else what was sent.
typedef struct given_inputs {
    uint8_t *had;          // What the world had of each slot once the tick's joins and leaves went in...
    uint8_t *sent;         // ...and what it was then given, for those of `given`
    purr_player_set given;
    purr_player_set as_came; // Those of `given` whose player sent just that
} given_inputs;

// What a slot's input was sent as in a tick, or, given none, what the world has of it, `is`
static const uint8_t *input_sent(const purr_game *g, const given_inputs *in, const uint32_t slot, const uint8_t *is)
{
    return purr_players_has(&in->given, slot) ? in->sent + (size_t)slot * g->input_size : is;
}

// Takes movement out of an input the world already holds, without checking Sanitize
static void clear_movement(const purr_game *g, void *input)
{
    if (g->clear_movement) g->clear_movement(input);
    else if (g->spend_input) g->spend_input(input);
}

// Whether a slot's input `now` is what a world that had `was` comes to by itself in a tick given none: the same, or,
// with the movement in it gone, what's left. `spent` is room for an input
static bool input_stays(const purr_game *g, const uint8_t *was, const uint8_t *now, uint8_t *spent)
{
    if (!g->clear_movement && !g->spend_input) return memcmp(was, now, g->input_size) == 0;
    memcpy(spent, was, g->input_size);
    clear_movement(g, spent); // (Both are as Sanitize left them)
    return memcmp(spent, now, g->input_size) == 0;
}

// Copies `count` bits starting at `src_bit` in `src` into `dst`.
static void bits_copy(purr_bits *dst, const uint8_t *src, uint32_t src_bit, uint32_t count)
{
    if (!count || dst->overflow) return;
    if (dst->bit > dst->capacity * 8u || count > dst->capacity * 8u - dst->bit) {
        dst->overflow = true;
        return;
    }
    if ((dst->bit & 7u) == (src_bit & 7u)) {
        if (dst->bit & 7u) {
            const uint32_t off = dst->bit & 7u;
            uint32_t n = 8u - off;
            if (count < n) n = count;
            const uint32_t mask = (1u << n) - 1u;
            const uint32_t bits = (src[src_bit >> 3] >> off) & mask;
            dst->data[dst->bit >> 3] = (uint8_t)((dst->data[dst->bit >> 3] & ~(mask << off)) | (bits << off));
            src_bit += n;
            dst->bit += n;
            count -= n;
        }
        const uint32_t full = count >> 3;
        if (full) memcpy(dst->data + (dst->bit >> 3), src + (src_bit >> 3), full);
        const uint32_t rem = count & 7u;
        if (rem) dst->data[(dst->bit >> 3) + full] = (uint8_t)(src[(src_bit >> 3) + full] & ((1u << rem) - 1u));
        dst->bit += count;
        return;
    }
    while (count >= 64u) { // 56 at a time: the 8 bytes from either's first are all in it
        uint64_t from, to;
        memcpy(&from, src + (src_bit >> 3), sizeof from);
        memcpy(&to, dst->data + (dst->bit >> 3), sizeof to);
        const uint32_t d_off = dst->bit & 7u;
        to = (to & ((1ull << d_off) - 1u)) | (from >> (src_bit & 7u) & 0xFFFFFFFFFFFFFFull) << d_off;
        memcpy(dst->data + (dst->bit >> 3), &to, sizeof to);
        src_bit += 56u;
        dst->bit += 56u;
        count -= 56u;
    }
    while (count > 0) {
        const uint32_t s_byte = src_bit >> 3, s_off = src_bit & 7u;
        const uint32_t d_byte = dst->bit >> 3, d_off = dst->bit & 7u;
        uint32_t n = 8u - s_off;
        if (8u - d_off < n) n = 8u - d_off;
        if (count < n) n = count;
        const uint32_t mask = (1u << n) - 1u;
        const uint32_t bits = (src[s_byte] >> s_off) & mask;
        if (d_off == 0) dst->data[d_byte] = (uint8_t)bits;
        else dst->data[d_byte] = (uint8_t)((dst->data[d_byte] & ~(mask << d_off)) | (bits << d_off));
        src_bit += n;
        dst->bit += n;
        count -= n;
    }
}

// Packs a slot's input into `b` as a delta from `previous`: what Sanitize made (`is`) when packing, decoding and
// sanitizing it again gives byte-for-byte `is`, so held fields Sanitize changed don't differ every tick; else `sent`.
static void pack_frame_input_bits(const purr_game *g, const uint8_t *sent, const uint8_t *is, const uint8_t *previous,
                                  uint8_t *check, purr_bits *b)
{
    if (sent == is || !g->sanitize_input || memcmp(sent, is, g->input_size) == 0) {
        g->write_input_delta_bits(sent, previous, b);
        return;
    }
    const purr_bits start = *b;
    g->write_input_delta_bits(is, previous, b);
    if (!b->overflow) {
        purr_bits rb = {b->data, b->capacity, start.bit, false};
        g->read_input_delta_bits(&rb, previous, check);
        if (!rb.overflow && rb.bit == b->bit) {
            g->sanitize_input(check);
            if (memcmp(check, is, g->input_size) == 0) return;
        }
    }
    *b = start;
    g->write_input_delta_bits(sent, previous, b);
}

// Same for byte-packed frame inputs
static uint32_t pack_frame_input_bytes(const purr_game *g, const uint8_t *sent, const uint8_t *is,
                                       const uint8_t *previous, uint8_t *check, uint8_t *packed)
{
    if (sent != is && g->sanitize_input && (!g->write_input_delta || g->read_input_delta)
        && memcmp(sent, is, g->input_size) != 0) {
        const bool delta = g->write_input_delta != NULL;
        const uint32_t n = delta ? g->write_input_delta(is, previous, packed, g->max_input_bytes)
                                 : g->write_input(is, packed, g->max_input_bytes);
        if (n > 0) {
            const bool ok = delta ? g->read_input_delta(packed, n, previous, check) : g->read_input(packed, n, check);
            if (ok) {
                g->sanitize_input(check);
                if (memcmp(check, is, g->input_size) == 0) return n;
            }
        }
    }
    return g->write_input_delta ? g->write_input_delta(sent, previous, packed, g->max_input_bytes)
                                : g->write_input(sent, packed, g->max_input_bytes);
}

static void free_frame_inputs(frame_inputs *f)
{
    free(f->after);
    free(f->allowed_before);
    free(f->changed);
    free(f->changed_slots);
    free(f->packed_at);
    free(f->packed.data);
    *f = (frame_inputs){0};
}

static void free_server_tick_scratch(purr_server *s)
{
    free_frame_inputs(&s->tick_batch);
    free(s->client_frame_out.data);
    free(s->client_frame_shared.data);
    free(s->client_frame_inputs.data);
    free(s->client_frame_commands.data);
    free(s->tick_recipients);
    free(s->tick_hashes);
    free(s->tick_came);
    free(s->tick_inputs_had);
    free(s->tick_journals);
    s->client_frame_out = (purr_writer){0};
    s->client_frame_shared = (purr_writer){0};
    s->client_frame_inputs = (purr_writer){0};
    s->client_frame_commands = (purr_writer){0};
    s->tick_recipients = NULL;
    s->tick_hashes = NULL;
    s->tick_came = NULL;
    s->tick_inputs_had = NULL;
    s->tick_inputs_cap = 0;
    s->tick_journals = NULL;
}

static bool make_frame_inputs(purr_server *s, const void *before, const given_inputs *in, const purr_player_id *recipients,
                              const uint32_t count, frame_inputs *f)
{
    const purr_game *g = s->game;
    if (!g->client_input_masks || !in->had || !count) return false;
    f->slots = s->players + 1u;
    const size_t all = (size_t)f->slots * g->input_size;
    const size_t need_after = all + 2u * (size_t)g->input_size;
    const size_t need_allowed = 2u * (size_t)count * f->slots;
    if (need_after > f->after_cap) {
        uint8_t *buf = realloc(f->after, need_after);
        if (!buf) purr_out_of_memory();
        f->after = buf;
        f->after_cap = need_after;
    }
    if (need_allowed > f->allowed_cap) {
        uint8_t *buf = realloc(f->allowed_before, need_allowed);
        if (!buf) purr_out_of_memory();
        f->allowed_before = buf;
        f->allowed_cap = need_allowed;
    }
    if (f->slots > f->slots_cap) {
        uint8_t *ch = realloc(f->changed, f->slots);
        uint32_t *cs = realloc(f->changed_slots, (size_t)f->slots * sizeof *cs);
        uint32_t *pa = realloc(f->packed_at, 2u * (size_t)f->slots * sizeof *pa);
        if (!ch || !cs || !pa) purr_out_of_memory();
        f->changed = ch;
        f->changed_slots = cs;
        f->packed_at = pa;
        f->slots_cap = f->slots;
    }
    f->before = in->had;
    f->none = f->after + all;
    f->spent = f->none + g->input_size;
    f->allowed_after = f->allowed_before + (size_t)count * f->slots;
    f->packed_size = f->packed_at + f->slots;
    f->packed.grows = true;
    f->packed.size = 0;
    f->packed.overflow = false;
    f->changed_mask = (purr_player_set){0};
    f->packed_bits_total = 0;
    const bool packed_bits = packed_frame_inputs(g);
    uint32_t changed_count = 0;
    for (uint32_t slot = 0; slot < f->slots; slot++) {
        const uint8_t *was = f->before + (size_t)slot * g->input_size;
        uint8_t *is = f->after + (size_t)slot * g->input_size;
        g->world_input(s->world, slot, is);
        f->changed[slot] = !input_stays(g, was, is, f->spent);
        f->packed_at[slot] = 0;
        f->packed_size[slot] = 0;
        if (f->changed[slot]) {
            f->changed_slots[changed_count++] = slot;
            purr_players_add(&f->changed_mask, slot);
        }
    }
    f->changed_count = changed_count;
    if (changed_count && packed_bits) {
        const uint32_t max = g->max_input_bytes ? g->max_input_bytes : 1u;
        if (changed_count > UINT32_MAX / max) purr_out_of_memory();
        const uint32_t cap = changed_count * max;
        if (cap > f->packed.capacity) {
            uint8_t *buf = realloc(f->packed.data, cap);
            if (!buf) purr_out_of_memory();
            f->packed.data = buf;
            f->packed.capacity = cap;
        }
        purr_bits fb = {f->packed.data, f->packed.capacity, 0, false};
        for (uint32_t k = 0; k < changed_count; k++) {
            const uint32_t slot = f->changed_slots[k];
            const uint8_t *was = f->before + (size_t)slot * g->input_size;
            const uint8_t *is = f->after + (size_t)slot * g->input_size;
            const uint8_t *sent = input_sent(g, in, slot, is);
            f->packed_at[slot] = fb.bit;
            pack_frame_input_bits(g, sent, is, was, f->spent, &fb);
            f->packed_size[slot] = fb.bit - f->packed_at[slot];
        }
        if (fb.overflow) return false;
        f->packed_bits_total = fb.bit;
        f->packed.size = purr_bits_end(&fb);
    } else if (changed_count) {
        uint8_t *packed = s->scratch + (size_t)4u * g->input_size;
        for (uint32_t k = 0; k < changed_count; k++) {
            const uint32_t slot = f->changed_slots[k];
            const uint8_t *was = f->before + (size_t)slot * g->input_size;
            const uint8_t *is = f->after + (size_t)slot * g->input_size;
            const uint8_t *sent = input_sent(g, in, slot, is);
            f->packed_at[slot] = f->packed.size;
            const uint32_t n = pack_frame_input_bytes(g, sent, is, was, f->spent, packed);
            purr_write_bytes(&f->packed, packed, n);
            f->packed_size[slot] = n;
        }
        if (f->packed.overflow) purr_out_of_memory();
    }
    g->client_input_masks(before, recipients, count, f->allowed_before, f->none);
    g->client_input_masks(s->world, recipients, count, f->allowed_after, f->none);
    f->none_stays = input_stays(g, f->none, f->none, f->spent);
    const size_t mask_bytes = (size_t)count * f->slots;
    f->masks_same = memcmp(f->allowed_before, f->allowed_after, mask_bytes) == 0;
    f->all_empty = changed_count == 0 && f->masks_same && f->none_stays;
    f->all_full = false;
    if (packed_bits && changed_count > 0 && f->masks_same && f->none_stays) {
        bool row0_ok = true;
        for (uint32_t k = 0; k < changed_count; k++) {
            if (!f->allowed_before[f->changed_slots[k]]) { row0_ok = false; break; }
        }
        if (row0_ok && (count <= 1u || memcmp(f->allowed_before, f->allowed_before + f->slots, (size_t)(count - 1u) * f->slots) == 0)) {
            f->all_full = true;
        }
    }
    return true;
}

// A recipient's inputs of a frame (the `index`th of frame_inputs' recipients): each slot as it may have it, where it changed
static void write_frame_inputs(purr_server *s, const frame_inputs *f, const given_inputs *in, const uint32_t index,
                               purr_player_set *mask, purr_writer *inputs, purr_bits *ib)
{
    if (f->all_empty) return;
    if (f->all_full && ib && ib->bit == 0 && f->packed.size <= ib->capacity) {
        *mask = f->changed_mask;
        if (f->packed.size) memcpy(ib->data, f->packed.data, f->packed.size);
        ib->bit = f->packed_bits_total;
        if (s->slot_at) memcpy(s->slot_at, f->packed_at, 2u * (size_t)f->slots * sizeof *s->slot_at);
        return;
    }
    const purr_game *g = s->game;
    uint32_t *const places = s->slot_at;
    const uint8_t *was_allowed = f->allowed_before + (size_t)index * f->slots;
    const uint8_t *is_allowed = f->allowed_after + (size_t)index * f->slots;
    const bool only_changed = f->masks_same && f->none_stays;
    const uint32_t limit = only_changed ? f->changed_count : f->slots;
    if (ib) {
        uint32_t run_at = 0, run_bits = 0;
        for (uint32_t k = 0; k < limit; k++) {
            const uint32_t slot = only_changed ? f->changed_slots[k] : k;
            const uint8_t was_ok = was_allowed[slot], is_ok = is_allowed[slot];
            if (was_ok && is_ok) {
                if (!f->changed[slot]) continue;
                purr_players_add(mask, slot);
                if (run_bits && run_at + run_bits == f->packed_at[slot]) {
                    run_bits += f->packed_size[slot];
                } else {
                    if (run_bits) bits_copy(ib, f->packed.data, run_at, run_bits);
                    run_at = f->packed_at[slot];
                    run_bits = f->packed_size[slot];
                }
                if (places) {
                    places[slot] = ib->bit + run_bits - f->packed_size[slot];
                    places[f->slots + slot] = f->packed_size[slot];
                }
                continue;
            }
            if (!was_ok && !is_ok && f->none_stays) continue;
            const uint8_t *previous = was_ok ? f->before + (size_t)slot * g->input_size : f->none;
            const uint8_t *current = is_ok ? f->after + (size_t)slot * g->input_size : f->none;
            if (input_stays(g, previous, current, f->spent)) continue;
            if (run_bits) {
                bits_copy(ib, f->packed.data, run_at, run_bits);
                run_bits = 0;
            }
            purr_players_add(mask, slot);
            const uint32_t start = ib->bit;
            pack_frame_input_bits(g, is_ok ? input_sent(g, in, slot, current) : current, current, previous, f->spent, ib);
            if (places) {
                places[slot] = start;
                places[f->slots + slot] = ib->bit - start;
            }
        }
        if (run_bits) bits_copy(ib, f->packed.data, run_at, run_bits);
        return;
    }
    uint8_t *packed = s->scratch + (size_t)4u * g->input_size;
    for (uint32_t k = 0; k < limit; k++) {
        const uint32_t slot = only_changed ? f->changed_slots[k] : k;
        const uint8_t was_ok = was_allowed[slot], is_ok = is_allowed[slot];
        if (was_ok && is_ok) {
            if (!f->changed[slot] || !f->packed_size[slot]) continue;
            purr_players_add(mask, slot);
            purr_write_varint(inputs, f->packed_size[slot]);
            purr_write_bytes(inputs, f->packed.data + f->packed_at[slot], f->packed_size[slot]);
            continue;
        }
        if (!was_ok && !is_ok && f->none_stays) continue;
        const uint8_t *previous = was_ok ? f->before + (size_t)slot * g->input_size : f->none;
        const uint8_t *current = is_ok ? f->after + (size_t)slot * g->input_size : f->none;
        if (input_stays(g, previous, current, f->spent)) continue;
        const uint32_t n = pack_frame_input_bytes(g, is_ok ? input_sent(g, in, slot, current) : current, current,
                                                  previous, f->spent, packed);
        if (!n) continue;
        purr_players_add(mask, slot);
        purr_write_varint(inputs, n);
        purr_write_bytes(inputs, packed, n);
    }
}

// Which of a tick's commands each of its `count` recipients runs itself: a
// row of them a command. A big one it does only where its bytes came ahead.
static bool *command_recipients(purr_server *s, const void *before, const ran_commands *ran,
                                const purr_player_id *recipients, const uint32_t count)
{
    const purr_game *g = s->game;
    if (!ran->count || !count) return NULL;
    bool *runs = purr_alloc_zeroed((size_t)ran->count * count, sizeof *runs);
    for (uint32_t k = 0; g->command_runs && k < ran->count; k++) {
        const ran_command *cmd = &ran->items[k];
        const published *p = big_command(cmd->size) && cmd->number ? published_by_number(s, cmd->number) : NULL;
        if (big_command(cmd->size) && !p) continue;
        bool *row = runs + (size_t)k * count;
        g->command_runs(before, s->world, cmd->data, cmd->size, recipients, count, row);
        for (uint32_t i = 0; p && i < count; i++) {
            const uint32_t player = (uint32_t)purr_player_index(recipients[i]);
            row[i] = row[i] && purr_players_has(&p->who, player) && purr_players_has(&p->acked, player);
        }
    }
    return runs;
}

// The commands of a recipient's frame (the `index`th of `count`, a column of
// command_recipients' rows), as dispatch_commands writes a frame's. One of its
// own that only the server ran goes with a size of 0 and its channel, so the
// player's world counts it. Whether there's one it isn't told of.
static bool write_frame_commands(const ran_commands *ran, const bool *runs, const uint32_t count, const uint32_t index,
                                 const uint32_t recipient, purr_writer *out, uint32_t *told)
{
    bool lacks = false;
    for (uint32_t k = 0; k < ran->count; k++) {
        const ran_command *cmd = &ran->items[k];
        const bool runs_it = runs[(size_t)k * count + index];
        lacks |= !runs_it;
        if (!runs_it && cmd->player != recipient) continue;
        ++*told;
        purr_write_varint(out, cmd->player);
        purr_write_varint(out, cmd->sequence);
        purr_write_varint(out, runs_it ? cmd->size : 0u);
        if (!runs_it) purr_write_varint(out, cmd->channel);
        else if (big_command(cmd->size)) purr_write_varint(out, cmd->number);
        else purr_write_bytes(out, cmd->data, cmd->size);
    }
    return lacks;
}

typedef struct parsed_frame_header {
    uint8_t parts;
    uint32_t events;
    uint32_t events_at;
    uint32_t events_size;
    purr_player_set late;
    bool any_late;
} parsed_frame_header;

static parsed_frame_header parse_frame_header(const purr_server *s, const purr_game *g)
{
    purr_reader source = {s->frame, frame_capacity(g), 8, false};
    parsed_frame_header h = {0};
    h.parts = purr_read_u8(&source);
    h.events_at = source.at;
    h.events = h.parts & FRAME_EVENTS ? purr_read_varint(&source) : 0u;
    skip_events(&source, h.events);
    h.events_size = source.at - h.events_at;
    if (h.parts & FRAME_INPUTS) read_players(&source);
    if (h.parts & FRAME_LATE) {
        h.late = read_players(&source);
        h.any_late = purr_players_any(&h.late);
    }
    return h;
}

static void store_client_frame(purr_server *s, connection *c, const void *before, const given_inputs *in, const uint32_t tick,
                                const parsed_frame_header *hdr, purr_event_log *events_log, const uint64_t hash,
                                const frame_inputs *batch, const uint32_t batch_index, const uint32_t recipients,
                                const ran_commands *ran, const bool *runs)
{
    const purr_game *g = s->game;
    const purr_player_id player = purr_player_from_index((int32_t)(c - s->connections));
    for (uint32_t at = 0; events_log && at < events_log->size;) {
        purr_heard *heard = (purr_heard *)(events_log->bytes + at);
        at += heard->size;
        heard->tick = tick;
    }
    const uint8_t source_parts = hdr->parts;
    const uint32_t events_at = hdr->events_at;
    const uint32_t events = hdr->events;
    const uint32_t events_size = hdr->events_size;
    // A late-input hint is useful only for this machine's real samples.
    purr_player_set late = {0};
    const uint32_t recipient = (uint32_t)(c - s->connections);
    if (hdr->any_late) {
        if (purr_players_has(&hdr->late, recipient)) purr_players_add(&late, recipient);
        if (c->local && purr_players_has(&hdr->late, s->players)) purr_players_add(&late, s->players);
    }
    const bool packed_bits = packed_frame_inputs(g);
    purr_writer *inputs = &s->client_frame_inputs;
    inputs->grows = true;
    inputs->size = 0;
    inputs->overflow = false;
    purr_bits ib = {s->frame + frame_capacity(g), frame_capacity(g), 0, false};
    purr_player_set mask = {0};
    uint8_t *all_inputs = NULL;
    size_t all_size = 0;
    if (batch) write_frame_inputs(s, batch, in, batch_index, &mask, inputs, packed_bits ? &ib : NULL);
    else if (g->filter_client_inputs && in->had) {
        const size_t slots = (size_t)s->players + 1u;
        if ((size_t)g->input_size > SIZE_MAX / 3u / slots) purr_out_of_memory();
        all_size = slots * g->input_size;
        all_inputs = purr_alloc(3u * all_size); // Before the tick, after it, and as they're told
        memcpy(all_inputs, in->had, all_size);
        for (uint32_t slot = 0; slot <= s->players; slot++) {
            uint8_t *is = all_inputs + all_size + (size_t)slot * g->input_size;
            g->world_input(s->world, slot, is);
            memcpy(is + all_size, input_sent(g, in, slot, is), g->input_size);
        }
        g->filter_client_inputs(before, player, all_inputs);
        g->filter_client_inputs(s->world, player, all_inputs + all_size);
        g->filter_client_inputs(s->world, player, all_inputs + 2u * all_size);
    }
    uint8_t *spent = s->scratch + (size_t)2u * g->input_size, *check = spent + g->input_size, *packed = check + g->input_size;
    for (uint32_t slot = 0; !batch && in->had && slot <= s->players; slot++) {
        uint8_t *previous = all_inputs ? all_inputs + (size_t)slot * g->input_size : s->scratch;
        uint8_t *current = all_inputs ? previous + all_size : s->scratch + g->input_size;
        if (!all_inputs) {
            memcpy(previous, in->had + (size_t)slot * g->input_size, g->input_size);
            g->world_input(s->world, slot, current);
            if (g->filter_client_input) {
                g->filter_client_input(before, player, slot, previous);
                g->filter_client_input(s->world, player, slot, current);
            }
        }
        if (input_stays(g, previous, current, spent)) continue;
        const uint8_t *sent = current;
        if (all_inputs) {
            sent = current + all_size;
        } else if (purr_players_has(&in->given, slot)) {
            sent = input_sent(g, in, slot, current);
            if (g->filter_client_input) {
                memcpy(spent, sent, g->input_size);
                g->filter_client_input(s->world, player, slot, spent);
                sent = spent;
            }
        }
        if (packed_bits) {
            purr_players_add(&mask, slot);
            const uint32_t start = ib.bit;
            pack_frame_input_bits(g, sent, current, previous, check, &ib);
            if (s->slot_at) {
                s->slot_at[slot] = start;
                s->slot_at[s->players + 1u + slot] = ib.bit - start;
            }
            continue;
        }
        const uint32_t n = pack_frame_input_bytes(g, sent, current, previous, check, packed);
        if (!n) continue;
        purr_players_add(&mask, slot);
        purr_write_varint(inputs, n);
        purr_write_bytes(inputs, packed, n);
    }
    free(all_inputs);
    const uint32_t ib_bytes = packed_bits && purr_players_any(&mask) ? purr_bits_end(&ib) : 0u;
    // (A journal has them as records of its own)
    uint32_t destroyed_count = !g->tick_client_events && g->client_destroyed
        ? g->client_destroyed(s->world, before, player, NULL, 0) : 0;
    purr_entity *destroyed = destroyed_count ? malloc((size_t)destroyed_count * sizeof *destroyed) : NULL;
    if (destroyed_count && !destroyed) purr_out_of_memory();
    if (destroyed_count) destroyed_count = g->client_destroyed(s->world, before, player, destroyed, destroyed_count);
    purr_writer *commands = &s->client_frame_commands;
    commands->grows = true;
    commands->size = 0;
    commands->overflow = false;
    uint32_t told = 0;
    const bool lacks = runs && write_frame_commands(ran, runs, recipients, batch_index, recipient, commands, &told);
    purr_writer *out = &s->client_frame_out;
    out->grows = true;
    out->size = 0;
    out->overflow = false;
    purr_write_u64(out, hash);
    const uint8_t parts = (uint8_t)((events ? FRAME_EVENTS : 0u) | (purr_players_any(&mask) ? FRAME_INPUTS : 0u)
        | (purr_players_any(&late) ? FRAME_LATE : 0u) | (told ? FRAME_COMMANDS : 0u) | (destroyed_count ? FRAME_DESTROYED : 0u)
        | (events_log && events_log->size ? FRAME_LOCAL_EVENTS : 0u));
    purr_write_u8(out, parts);
    if (events) purr_write_bytes(out, s->frame + events_at, events_size);
    if (parts & FRAME_INPUTS) write_players(out, &mask);
    if (parts & FRAME_LATE) write_players(out, &late);
    if (parts & FRAME_INPUTS) {
        if (packed_bits) {
            if (parts & FRAME_AFTER_INPUTS) purr_write_varint(out, ib_bytes);
            purr_write_bytes(out, ib.data, ib_bytes);
        } else {
            purr_write_bytes(out, inputs->data, inputs->size);
        }
    }
    if (told) {
        purr_write_varint(out, told);
        purr_write_bytes(out, commands->data, commands->size);
    }
    if (commands->overflow) purr_out_of_memory();
    if (destroyed_count) {
        purr_write_varint(out, destroyed_count);
        for (uint32_t i = 0; i < destroyed_count; i++) {
            purr_write_varint64(out, destroyed[i].birth);
            purr_write_varint64(out, destroyed[i].lineage);
        }
    }
    if (parts & FRAME_LOCAL_EVENTS) {
        const bool apart = events_log->apart || (source_parts & FRAME_SHARD) || (lacks && events_log->commanded);
        if (apart || c->journals_whole || !g->tick_own_events) {
            purr_writer journal = {.grows = true};
            purr_events_pack(&journal, events_log, tick, g->client_event_same);
            if (journal.overflow || journal.size > UINT32_MAX / 2u) purr_out_of_memory();
            purr_write_varint(out, journal.size << 1u | (apart ? 1u : 0u));
            purr_write_bytes(out, journal.data, journal.size);
            free(journal.data);
        } else {
            purr_write_varint(out, 0);
            purr_write_u32(out, purr_events_digest(events_log));
        }
    }
    free(destroyed);
    if (out->overflow) purr_out_of_memory();
    if (out->size > FRAME_MOST) {
        // An arbitrarily large destruction batch travels through the ordinary
        // chunked correction to bound ordinary projected frame reassembly.
        out->size = 9;
        out->data[8] = FRAME_REPAIR;
        if (parts & FRAME_LATE) { // ...but for this, by which the player's machine knows what movement it owes the match
            out->data[8] |= FRAME_LATE;
            write_players(out, &late);
            if (out->overflow) purr_out_of_memory();
        }
    }
    stored_frame *f = &c->client_frames[tick % s->w.history];
    if (!stored_frame_write(f, out->data, out->size)) purr_out_of_memory();
    // (What a filter made of the inputs isn't what came, where there are no masks to say whose it left)
    if (packed_bits && (batch || !(g->filter_client_input || g->filter_client_inputs))) {
        early_shorten(s, c, tick, out->data, out->size, &mask, &in->as_came,
                      batch ? batch->allowed_after + (size_t)batch_index * batch->slots : NULL);
    }
    purr_event_log_free(&f->events);
    f->tick = tick;
    if (events_log) { f->events = *events_log; *events_log = (purr_event_log){0}; }
}

// Runs one tick: joins and leaves, then the inputs that arrived for it, in
// slot order, the queued commands, then the systems. Clients do the same.
static void journal_tick(purr_server *s, uint32_t tick, const uint8_t *frame, uint32_t size, private_journal *journal);
static purr_event_log *mirror_hearing(purr_server *s, uint32_t tick);
static bool heard_here(const purr_server *s);
static void mirror_tick(purr_server *s, uint32_t tick, bool heard);
static void mirror_came(purr_server *s, uint32_t tick, uint8_t kind, uint32_t player);
static purr_client *mirrored(const purr_server *s, uint32_t tick);

// The server's world isn't one the players' last inputs went into, or its code makes another of them than it did: the
// next of each goes in though it's the same as the last
static void forget_last_inputs(purr_server *s)
{
    s->server_last_size = 0;
    for (uint32_t p = 0; p < s->players; p++) s->connections[p].last_size = 0;
}

// A tick in three parts, which server_tick runs one after another: what goes into it (tick_begin), the tick
// itself and the world's hash after it (tick_run), and what's made of it: its frame, its player's world and the
// others' projections (tick_end). Only tick_run may be on another thread (fly_tick), with nothing else touching
// the server or its world meanwhile.
typedef struct ticking {
    uint32_t tick;
    private_journal journal;
    private_journal *private;
    ran_commands ran;      // Its commands, for each player's frame, where players get projections
    void *before;          // The world before it, where players get projections
    given_inputs inputs;   // ...and its inputs, for their frames
    uint32_t size;         // Of its frame so far, in the server's `frame`
    purr_event_log *journals;
    purr_event_log *heard;
    bool kept;             // What it sends is kept for players who may be sent the world again (keep_events)...
    uint32_t heard_from;   // ...from here on in `heard`, where that has it
    const purr_jobs *jobs;
    uint64_t hash;
} ticking;

static void tick_begin(purr_server *s, ticking *t)
{
    const purr_game *g = s->game;
    const uint32_t tick = s->tick;
    *t = (ticking){.tick = tick, .jobs = s->desc.jobs,
                   .journal = {.commands = {.grows = true}, .shards = {.grows = true}, .downloads = {.grows = true}}};
    private_journal *private = t->private = g->client_state && s->desc.journal ? &t->journal : NULL;
    void *before = t->before = g->client_state ? calloc(1, g->world_size) : NULL;
    if (g->client_state && !before) purr_out_of_memory();
    if (before) g->copy_world(before, s->world);
    purr_writer w = {s->frame, frame_capacity(g), 0, false, false};
    purr_write_u64(&w, 0); // The hash, once the tick has run
    const uint32_t parts_at = w.size;
    purr_write_u8(&w, 0); // Which of what follows it has (FRAME_*), once it's known
    if (s->event_count) purr_write_varint(&w, s->event_count);
    for (uint32_t i = 0; i < s->event_count; i++) {
        const uint32_t player = s->events[i][1];
        const uint8_t kind = join_kind(s, (uint8_t)s->events[i][0], player);
        if (kind == EVENT_JOIN_REPLACING) purr_players_remove(&s->replaced, player);
        apply_event(g, s->world, kind, player, s->numbers[player]);
        if (kind != EVENT_NUMBER) keep_change(s, kind, player);
        mirror_came(s, tick, kind, player);
        purr_write_u8(&w, kind);
        purr_write_varint(&w, player);
        if (kind == EVENT_NUMBER) purr_write_varint(&w, s->numbers[player]);
    }
    const uint8_t events = s->event_count ? FRAME_EVENTS : 0u;
    s->event_count = 0;
    // A join and a leave change the player's input, on a client before it reads the tick's: so what a projection's
    // inputs differ from is the changed one
    if (before && g->set_input && g->world_input && g->write_input && g->input_size) {
        const size_t slots = (size_t)s->players + 1u;
        if ((size_t)g->input_size > SIZE_MAX / 2u / slots) purr_out_of_memory();
        const size_t need = 2u * slots * g->input_size;
        if (need > s->tick_inputs_cap) {
            uint8_t *buf = realloc(s->tick_inputs_had, need);
            if (!buf) purr_out_of_memory();
            s->tick_inputs_had = buf;
            s->tick_inputs_cap = need;
        }
        t->inputs.had = s->tick_inputs_had;
        t->inputs.sent = t->inputs.had + slots * g->input_size;
        for (uint32_t slot = 0; slot < slots; slot++) g->world_input(s->world, slot, t->inputs.had + (size_t)slot * g->input_size);
    }

    // Each input that changed. One that's the same as the slot's last is left
    // out: keeping the last input is the same as setting it again, but for its
    // movement, which goes into one tick (spent_input). They come
    // after the bits that say which, so they're made apart first.
    // With projections and no recording journal, each recipient's frame packs its own inputs in tick_end.
    const bool pack_server_inputs = !before || s->desc.journal != NULL;
    const bool packed_bits = packed_frame_inputs(g);
    purr_writer inputs = {s->frame + frame_capacity(g), frame_capacity(g), 0, false, false};
    purr_bits inputs_bits = {s->frame + frame_capacity(g), frame_capacity(g), 0, false};
    purr_player_set mask = {0};
    purr_player_set late = {0};
    const uint32_t server_slot = s->players; // The server's input, after the players'
    if (!s->slot_at && packed_bits && purr_game_hears_early(g)) {
        s->slot_at = purr_alloc_zeroed(2u * ((size_t)s->players + 1u), sizeof *s->slot_at);
    }
    uint32_t *const places = s->slot_at;
    const uint32_t max = g->max_input_bytes;
    uint8_t *input = s->input;
    uint32_t server_size = 0; // The server's input: its own player's, on the server's machine
    for (uint32_t p = 0; g->set_input && p < s->players; p++) {
        connection *c = &s->connections[p];
        if (!c->used) continue;
        const uint32_t slot = tick % s->w.inputs;
        note_wait(s, c, tick, c->input_tick[slot] == tick);
        uint32_t size = c->input_tick[slot] != tick
                                ? 0u
                                : canonical_input(g, c->inputs + (size_t)slot * max, c->input_size[slot], input, s->packed);
        if (size == 0) {
            purr_players_add(&late, p);
            if (c->local) purr_players_add(&late, server_slot);
            continue;
        }
        bool as_came = true;
        if (g->view_time && g->set_view_time) {
            purr_view_time view = g->view_time(input);
            const double at = (double)view.tick - 1.0 + (double)view.alpha;
            const double age = ((double)tick - at) / (double)s->desc.tick_rate;
            if (!view.valid || view.tick < 0 || !(view.alpha >= 0.0f && view.alpha <= 1.0f)
                || at < (double)c->view_start || at > (double)c->view_limit || at > (double)tick
                || !(g->max_rewind > 0.0f) || age > (double)g->max_rewind) {
                as_came = false;
                g->set_view_time(input, (purr_view_time){0});
                size = g->write_input(input, s->packed, max);
            } else if (g->world_tick) {
                // After purr_session_rewind, world Time.tick can sit behind session tick;
                // translate viewTime into world tick coordinates so Box2D/Box3D history lookups match.
                const int64_t shift = (int64_t)tick - (int64_t)g->world_tick(s->world);
                if (shift != 0) {
                    const int64_t mapped = (int64_t)view.tick - shift;
                    as_came = false;
                    g->set_view_time(input, mapped >= 0 && mapped <= INT32_MAX
                        ? (purr_view_time){(int32_t)mapped, view.alpha, true} : (purr_view_time){0});
                    size = g->write_input(input, s->packed, max);
                }
            }
        }
        if (c->local) {
            server_size = size;
            memcpy(input + g->input_size, s->packed, size);
        }
        uint8_t *last = c->inputs + (size_t)s->w.inputs * max;
        if (size == c->last_size && memcmp(last, s->packed, size) == 0) continue;
        memcpy(last, s->packed, size);
        c->last_size = size;
        if (pack_server_inputs) {
            if (packed_bits) {
                g->world_input(s->world, p, s->scratch);
                if (places) places[p] = inputs_bits.bit;
                g->write_input_delta_bits(input, s->scratch, &inputs_bits);
                if (places) places[s->players + 1u + p] = inputs_bits.bit - places[p];
            } else {
                put_input(s, &inputs, p, input, s->packed, size);
            }
        }
        g->set_input(s->world, purr_player_from_index((int32_t)p), input);
        if (t->inputs.sent) memcpy(t->inputs.sent + (size_t)p * g->input_size, input, g->input_size);
        purr_players_add(&mask, p);
        if (as_came) purr_players_add(&t->inputs.as_came, p);
        if (g->spend_input) c->last_size = spent_input(g, input, last);
    }
    const uint8_t *server_packed = input + g->input_size;
    if (server_size && !(server_size == s->server_last_size && memcmp(s->server_last, server_packed, server_size) == 0)) {
        memcpy(s->server_last, server_packed, server_size);
        s->server_last_size = server_size;
        g->read_input(server_packed, server_size, input);
        if (pack_server_inputs) {
            if (packed_bits) {
                g->world_input(s->world, server_slot, s->scratch);
                if (places) places[server_slot] = inputs_bits.bit;
                g->write_input_delta_bits(input, s->scratch, &inputs_bits);
                if (places) places[s->players + 1u + server_slot] = inputs_bits.bit - places[server_slot];
            } else {
                put_input(s, &inputs, server_slot, input, server_packed, server_size);
            }
        }
        g->set_server_input(s->world, input);
        if (t->inputs.sent) memcpy(t->inputs.sent + (size_t)server_slot * g->input_size, input, g->input_size);
        purr_players_add(&mask, server_slot);
        if (g->spend_input) s->server_last_size = spent_input(g, input, s->server_last);
    }
    t->inputs.given = mask;
    const bool any_input = purr_players_any(&mask);
    const bool frame_has_inputs = any_input && pack_server_inputs;
    const bool any_late = purr_players_any(&late);
    if (frame_has_inputs) write_players(&w, &mask);
    if (any_late) write_players(&w, &late);
    const uint32_t inputs_at = w.size;
    const uint32_t inputs_size = frame_has_inputs ? (packed_bits ? purr_bits_end(&inputs_bits) : inputs.size) : 0u;
    if (frame_has_inputs) purr_write_bytes(&w, packed_bits ? inputs_bits.data : inputs.data, inputs_size);
    // Build the command entries apart, so their count precedes them. The
    // temporary input bytes have already been copied into this frame.
    purr_writer commands = {s->frame + frame_capacity(g), frame_capacity(g), 0, false, false};
    const uint32_t command_count = dispatch_commands(s, &commands, private, &t->ran);
    if (command_count) {
        purr_write_varint(&w, command_count);
        purr_write_bytes(&w, commands.data, commands.size);
    }
    // Shard messages after the commands, applied in the same order by players, and the store's answers with them:
    // those that came while the ticks before ran
    receive_stored(s);
    purr_writer shard_messages = {s->frame + frame_capacity(g), frame_capacity(g), 0, false, false};
    const uint32_t shard_count = dispatch_injected(s, &shard_messages, private);
    if (shard_count) {
        purr_write_varint(&w, shard_count);
        purr_write_bytes(&w, shard_messages.data, shard_messages.size);
    }
    const uint8_t parts = (uint8_t)(events | (frame_has_inputs ? FRAME_INPUTS : 0u) | (any_late ? FRAME_LATE : 0u)
                                    | (command_count ? FRAME_COMMANDS : 0u) | (shard_count ? FRAME_SHARD : 0u));
    s->frame[parts_at] = parts;
    if (private && packed_bits && frame_has_inputs && (private->command_count || private->shard_count))
        private->packed_inputs_at = inputs_at;
    if (packed_bits && frame_has_inputs && (parts & FRAME_AFTER_INPUTS)) {
        const uint32_t prefix = varint_size(inputs_size);
        assert(w.size + prefix <= w.capacity);
        memmove(s->frame + inputs_at + prefix, s->frame + inputs_at, w.size - inputs_at);
        purr_writer pw = {s->frame + inputs_at, prefix, 0, false, false};
        purr_write_varint(&pw, inputs_size);
        w.size += prefix;
    }

    purr_event_log *journals = NULL;
    if (g->client_state && g->tick_client_events) {
        if (!s->tick_journals) {
            s->tick_journals = calloc(s->players, sizeof *s->tick_journals);
            if (!s->tick_journals) purr_out_of_memory();
        }
        journals = s->tick_journals;
    }
    // What this machine's own player's local handlers hear of the tick, the whole match's
    purr_event_log *heard = mirror_hearing(s, tick);
    // For who may be sent the world again, a scene's preparation is this tick's, and kept once, though it waits below
    t->kept = keeps_events(s);
    if (t->kept) keep_events(s, NULL, &s->preparation_events, s->prepared_kept, tick);
    else purr_skipped_free(&s->skipped);
    s->prepared_kept = s->preparation_events.size;
    if (heard) {
        t->heard_from = s->preparation_events.size;
        purr_event_log_take(heard, &s->preparation_events);
    // What a scene's preparation sent waits for a player here that's behind, or not loaded yet, to be level: it's
    // nobody's on a server with none, or whose host doesn't take what's heard
    } else if (!heard_here(s)) purr_event_log_clear(&s->preparation_events);
    if (!s->preparation_events.size) s->prepared_kept = 0;
    purr_event_log_clear(&s->skipped_run);
    s->skipped_run.verified = true;
    t->size = w.size;
    t->journals = journals;
    t->heard = heard;
}

static void tick_run(purr_server *s, ticking *t)
{
    const purr_game *g = s->game;
    // What the tick asks of the match's store goes beside the world, to be carried out once it has ended
    if (g->stored) purr_engine_of(g)->storage_bind(s->world, &s->storage);
    if (t->journals) g->tick_client_events(s->world, t->jobs, t->journals, t->heard);
    else if (t->heard || t->kept) g->tick_events(s->world, t->jobs, t->heard ? t->heard : &s->skipped_run);
    else g->tick(s->world, t->jobs);
    if (g->stored) purr_engine_of(g)->storage_unbind(s->world);
    t->hash = hash_of(g, s->world, t->jobs);
}

static void let_go_job(void *context)
{
    purr_server *s = context;
    free_world(s->game, s->letting_go);
    free(s->letting_go);
}

// Waits for the kept world being let go of on the pool's threads, helping, if one is.
static void let_go_settle(purr_server *s)
{
    if (!s->letting_go) return;
    const purr_jobs *jobs = s->desc.jobs;
    while (!__atomic_load_n(&s->letting.done, __ATOMIC_ACQUIRE)) {
        if (!jobs->help(jobs->self, true)) purr_yield();
    }
    s->letting_go = NULL;
}

// Lets go of a kept tick's world the ring no longer holds (and its memory): on the pool's background threads where
// it has two or more, as it's a pass over every page the world has (a world of 80,000 chunks, 2 ms), and nothing
// waits for it but the next one, a hot reload and the server's end. It shares its pages with the server's world and
// the kept worlds after it, which the tick, the players' checks and their repairs read, copy and write meanwhile:
// pages' references are counted atomically (purr/page.h), and what the world has alone is nobody else's. Its address
// isn't another world's until it's freed, so nothing kept by address (the projections' memos, frozen worlds' hashes)
// is taken for it.
static void let_go(purr_server *s, void *world)
{
    if (!world) return;
    let_go_settle(s);
    const purr_jobs *jobs = s->desc.jobs;
    if (!jobs || !jobs->background || !jobs->help || jobs->threads < 2u) {
        free_world(s->game, world);
        free(world);
        return;
    }
    // (A helper, as a repair's packing is: before the pool's other work, and what a thread waiting for one runs)
    s->letting_go = world;
    s->letting = (purr_background){.work = let_go_job, .context = s, .helper = true};
    jobs->background(jobs->self, &s->letting);
}

static void tick_end(purr_server *s, ticking *t)
{
    const purr_game *g = s->game;
    const uint32_t tick = t->tick;
    // The store: what the tick asked goes to the provider's own thread, carried out after what the ticks before
    // asked, or here and now where it has none; what loads and listings found goes to the first tick after it's
    // ready (receive_stored), which for one carried out here is the next. It's handed over once the tick's journal
    // record is written (below), so a host that keeps both has the record first.
    private_journal *private = t->private;
    void *before = t->before;
    purr_event_log *journals = t->journals;
    purr_event_log *heard = t->heard;
    const purr_writer w = {s->frame, frame_capacity(g), t->size, false, false};
    for (uint32_t p = 0; journals && s->preparation_journals && p < s->players; p++) {
        if (!s->preparation_journals[p].count) continue;
        purr_event_log_take(&s->preparation_journals[p], &journals[p]);
        const purr_event_log empty = journals[p];
        journals[p] = s->preparation_journals[p];
        journals[p].apart = true; // A client doesn't prepare scenes
        s->preparation_journals[p] = empty;
    }
    if (t->kept) keep_events(s, NULL, heard ? heard : &s->skipped_run, t->heard_from, tick);
    for (uint32_t p = 0; journals && g->verified_event && p < s->players; p++) {
        if (keeps_for(s, &s->connections[p])) keep_events(s, &s->connections[p], &journals[p], 0, tick);
    }
    s->tick++;
    s->ended = g->ended && g->ended(s->world);
    patch_u64(s->frame, t->hash);
    mirror_tick(s, tick, heard != NULL);

    keep_needed(s, tick);
    stored_frame *f = &s->frames[tick % s->w.history];
    const bool had = f->size != 0;
    const uint32_t old_tick = f->tick;
    void *old_world = f->world;
    if (!stored_frame_write(f, s->frame, w.size)) {
        free_world(g, before);
        free(before);
        for (uint32_t p = 0; journals && p < s->players; p++) {
            purr_event_log_free(&journals[p]);
            journals[p] = (purr_event_log){0};
        }
        free(t->journal.commands.data);
        free(t->journal.shards.data);
        free(t->journal.downloads.data);
        free_ran_commands(&t->ran);
        return;
    }
    if (had) keep_verified(s, old_tick, old_world);
    let_go(s, old_world);
    f->tick = tick;
    f->world = before;
    // Nothing changes a kept tick's world (server_world_at) until it's let go of: what it hashes to is worked out
    // once, for every repair of a player who confirmed it
    if (before && g->freeze_world) g->freeze_world(before);
    if (s->desc.journal) journal_tick(s, tick, stored_frame_bytes(f), w.size, private); // What went into the tick, for purr_replay
    if (s->desc.hold_store) purr_storage_take(&s->held, &s->storage); // Until its record is kept (store_release)
    else if (s->storage.count) purr_storage_send(&s->stored, &s->storage, s->desc.io, true);
    receive_stored(s);
    free(t->journal.commands.data);
    free(t->journal.shards.data);
    free(t->journal.downloads.data);
    if (before) {
        // Every player's projection hash: at once where the game can, as most of it is alike for them all
        if (!s->tick_recipients) {
            s->tick_recipients = malloc(((size_t)s->players + 1u) * sizeof *s->tick_recipients);
            s->tick_hashes = malloc(((size_t)s->players + 1u) * sizeof *s->tick_hashes);
            s->tick_came = malloc(((size_t)s->players + 1u) * sizeof *s->tick_came);
            if (!s->tick_recipients || !s->tick_hashes || !s->tick_came) purr_out_of_memory();
        }
        purr_player_id *const recipients = s->tick_recipients;
        uint64_t *const hashes = s->tick_hashes;
        uint32_t count = 0;
        for (uint32_t p = 0; p < s->players; p++) {
            const connection *c = &s->connections[p];
            if (c->used && c->greeted && !mirrors(s, c)) recipients[count++] = purr_player_from_index((int32_t)p);
        }
        // (On the tick's threads where the game's check reads its rows in parts: the same hashes either way)
        const purr_engine *const engine = purr_engine_of(g);
        const purr_jobs *const loops = engine->loops_enter(t->jobs);
        if (g->client_hashes && count) g->client_hashes(s->world, recipients, count, hashes, &t->hash);
        else for (uint32_t i = 0; i < count; i++) hashes[i] = g->client_hash(s->world, recipients[i]);
        engine->loops_leave(loops);
        if (g->client_came && count) {
            bool *const came = s->tick_came;
            g->client_came(s->world, recipients, count, came);
            for (uint32_t i = 0; i < count; i++) {
                if (came[i]) s->connections[purr_player_index(recipients[i])].came_at = tick + 1u;
            }
        }
        frame_inputs *const batch = &s->tick_batch;
        const bool batched = make_frame_inputs(s, before, &t->inputs, recipients, count, batch);
        early_masks(s, batched ? batch->allowed_after : NULL, recipients, count);
        bool *runs = command_recipients(s, before, &t->ran, recipients, count);
        const parsed_frame_header hdr = parse_frame_header(s, g);
        bool shared_ready = false;
        uint8_t *shared_buf = NULL;
        uint32_t shared_size = 0;
        if (batched && (batch->all_empty || batch->all_full) && !hdr.events && !hdr.any_late
            && !runs && (g->tick_client_events || !g->client_destroyed)) {
            purr_writer *out = &s->client_frame_shared;
            out->grows = true;
            out->size = 0;
            out->overflow = false;
            purr_write_u64(out, 0);
            if (batch->all_empty) {
                purr_write_u8(out, 0u);
            } else {
                purr_write_u8(out, FRAME_INPUTS);
                write_players(out, &batch->changed_mask);
                purr_write_bytes(out, batch->packed.data, batch->packed.size);
            }
            if (out->overflow) purr_out_of_memory();
            if (out->size > FRAME_MOST) {
                out->size = 9;
                out->data[8] = FRAME_REPAIR;
            }
            if (batch->all_full && s->slot_at) {
                memcpy(s->slot_at, batch->packed_at, 2u * (size_t)batch->slots * sizeof *s->slot_at);
            }
            shared_buf = out->data;
            shared_size = out->size;
            shared_ready = true;
        }
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t p = (uint32_t)purr_player_index(recipients[i]);
            purr_event_log *ev = journals ? &journals[p] : NULL;
            if (shared_ready && (!ev || !ev->size)) {
                stored_frame *cf = &s->connections[p].client_frames[tick % s->w.history];
                patch_u64(shared_buf, hashes[i]);
                if (!stored_frame_write(cf, shared_buf, shared_size)) purr_out_of_memory();
                if (batch->all_full) {
                    early_shorten(s, &s->connections[p], tick, shared_buf, shared_size, &batch->changed_mask, &t->inputs.as_came,
                                  batch->allowed_after + (size_t)i * batch->slots);
                }
                purr_event_log_free(&cf->events);
                cf->tick = tick;
                if (ev) { cf->events = *ev; *ev = (purr_event_log){0}; }
            } else {
                store_client_frame(s, &s->connections[p], before, &t->inputs, tick, &hdr, ev, hashes[i],
                                   batched ? batch : NULL, i, count, &t->ran, runs);
            }
        }
        free(runs);
        free_ran_commands(&t->ran);
    }
    for (uint32_t p = 0; !before && s->slot_at && purr_players_any(&t->inputs.as_came) && p < s->players; p++) {
        connection *c = &s->connections[p];
        if (c->used && c->greeted && !mirrors(s, c)) {
            early_shorten(s, c, tick, s->frame, w.size, &t->inputs.given, &t->inputs.as_came, NULL);
        }
    }
    for (uint32_t p = 0; journals && p < s->players; p++) {
        purr_event_log_free(&journals[p]);
        journals[p] = (purr_event_log){0};
    }
}

static void server_tick(purr_server *s)
{
    ticking t;
    tick_begin(s, &t);
    purr_engine_of(s->game)->ticks_settle(); // One tick at a time: a game's C keeps what one tick makes, whoever's it is
    tick_run(s, &t);
    tick_end(s, &t);
}

// On the pool's leading thread: the tick a session's frame goes on beside.
static void flight_work(void *context)
{
    purr_server *s = context;
    const uint64_t began = purr_time_now_ns();
    tick_run(s, s->flight);
    s->flight_ns = purr_time_now_ns() - began;
    __atomic_store_n(&s->flight_done, 1u, __ATOMIC_RELEASE);
}

// Whether the next tick can run beside its session's frame: the session asked, the pool has a thread to lead it,
// and this machine's player is level with the server, so that what views draw meanwhile is its worlds, which
// only share the server's pages, and nothing of its goes on from the server's world until the tick has ended.
static bool can_fly(const purr_server *s)
{
    const purr_jobs *jobs = s->desc.jobs;
    return s->alongside && jobs && jobs->lead && jobs->led && s->twin && mirrored(s, s->tick) != NULL;
}

// Begins a tick and hands it to the leading thread. It ends in `land`.
static void fly_tick(purr_server *s, const double now)
{
    const purr_jobs *jobs = s->desc.jobs;
    if (!s->flight) s->flight = purr_alloc_zeroed(1, sizeof *s->flight);
    tick_begin(s, s->flight);
    // Timed apart: the host reads its profile while this runs
    s->flight_jobs = *jobs;
    s->flight_jobs.profile = jobs->profile ? &s->flight_profile : NULL;
    s->flight->jobs = &s->flight_jobs;
    s->flight_twin = s->twin;
    s->flew_at = now;
    __atomic_store_n(&s->flight_done, 0u, __ATOMIC_RELEASE);
    s->flying = true;
    s->flight_led = jobs->lead(jobs->self, flight_work, s);
    if (s->flight_led) {
        purr_engine_of(s->game)->tick_beside(jobs, &s->flight_done, NULL); // For C a tick and local code share
    } else { // No thread for it after all: here, and it ends at the next update all the same
        purr_engine_of(s->game)->ticks_settle(); // As in server_tick
        flight_work(s);
    }
}

// Ends the tick that runs beside the frame, waiting for it where it hasn't returned. Nothing without one.
static void land(purr_server *s)
{
    if (!s->flying) return;
    const purr_jobs *jobs = s->desc.jobs;
    if (s->flight_led) purr_engine_of(s->game)->tick_ended(jobs, &s->flight_done);
    s->flying = false;
    s->flights++;
    s->landed_ns = s->flight_ns;
    if (jobs->profile) purr_profile_take_ticks(jobs->profile, &s->flight_profile);
    else purr_profile_free(&s->flight_profile);
    purr_client *const twin = s->twin;
    s->twin = s->flight_twin;
    tick_end(s, s->flight);
    s->twin = twin;
    s->flight_twin = NULL;
}

// ---------------------------------------------------------------------------
// The journal (purr_server_desc.journal): a tick's frame, as players get it,
// then the bytes of each big command or shard message it names by download:
// u32 tick, u32 the frame's size, the frame, u32 how many named, then each
// u32 number, u32 size and its bytes.

// Goes through a frame, giving each download it names; false for bytes that
// aren't one. `players` is how many the game takes.
static bool frame_names_each(const uint8_t *data, const uint32_t size, const uint32_t players, const bool packed_bits,
                             void (*each)(void *context, uint32_t number, uint32_t size), void *context)
{
    purr_reader r = {data, size, 0, false};
    purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    const uint32_t events = parts & FRAME_EVENTS ? purr_read_varint(&r) : 0u;
    if (events > EVENTS_PER_PLAYER * players) return false;
    skip_events(&r, events);
    const purr_player_set none = {0};
    const purr_player_set mask = parts & FRAME_INPUTS ? read_players(&r) : none;
    if (parts & FRAME_LATE) read_players(&r);
    if (parts & FRAME_INPUTS) {
        if (packed_bits) {
            if (parts & FRAME_AFTER_INPUTS) {
                if (!purr_read_bytes(&r, purr_read_varint(&r))) return false;
            } else {
                r.at = r.size;
            }
        } else {
            for (uint32_t slot = 0; slot <= players; slot++) {
                if (purr_players_has(&mask, slot) && !purr_read_bytes(&r, purr_read_varint(&r))) return false;
            }
        }
    }
    const uint32_t commands = parts & FRAME_COMMANDS ? purr_read_varint(&r) : 0u;
    if (commands > PURR_COMMANDS_PER_TICK) return false;
    for (uint32_t i = 0; i < commands && !r.failed; i++) {
        purr_read_varint(&r);
        purr_read_varint(&r);
        const uint32_t n = purr_read_varint(&r);
        if (big_command(n)) each(context, purr_read_varint(&r), n);
        else purr_read_bytes(&r, n);
    }
    const uint32_t messages = parts & FRAME_SHARD ? purr_read_varint(&r) : 0u;
    if (messages > PURR_SHARD_MESSAGES_PER_TICK + PURR_STORED_PER_TICK) return false; // A journal's record has the store's answers too
    for (uint32_t i = 0; i < messages && !r.failed; i++) {
        const uint32_t n = purr_read_varint(&r);
        uint32_t number;
        (void)read_message(&r, n, &number);
        if (number) each(context, number, n);
    }
    return !r.failed;
}

typedef struct journal_names {
    purr_server *server;
    purr_writer *out;
    uint32_t count;
    bool missing;
} journal_names;

static void journal_name(void *context, const uint32_t number, const uint32_t size)
{
    journal_names *j = context;
    const published *p = published_by_number(j->server, number);
    if (!p || p->size != size) {
        j->missing = true;
        return;
    }
    purr_write_u32(j->out, number);
    purr_write_u32(j->out, p->size);
    purr_write_bytes(j->out, p->data, p->size);
    j->count++;
}

static void journal_tick(purr_server *s, const uint32_t tick, const uint8_t *frame, const uint32_t size,
                         private_journal *private)
{
    purr_writer full = {.grows = true};
    if (private) {
        // Only the journal has these private sections. Its packed inputs now need a byte count,
        // while the stored frame still ends at the inputs.
        const uint32_t at = private->packed_inputs_at;
        if (at) {
            purr_write_bytes(&full, frame, at);
            purr_write_varint(&full, size - at);
        }
        purr_write_bytes(&full, frame + at, size - at);
        if (full.overflow) purr_out_of_memory();
        if (private->command_count) {
            full.data[8] |= FRAME_COMMANDS;
            purr_write_varint(&full, private->command_count);
            purr_write_bytes(&full, private->commands.data, private->commands.size);
        }
        if (private->shard_count) {
            full.data[8] |= FRAME_SHARD;
            purr_write_varint(&full, private->shard_count);
            purr_write_bytes(&full, private->shards.data, private->shards.size);
        }
    }
    purr_writer w = {.grows = true};
    purr_write_u32(&w, tick);
    purr_write_u32(&w, private ? full.size : size);
    purr_write_bytes(&w, private ? full.data : frame, private ? full.size : size);
    const uint32_t count_at = w.size;
    purr_write_u32(&w, 0u);
    journal_names names = {s, &w, 0u, false};
    if (private) {
        purr_write_bytes(&w, private->downloads.data, private->downloads.size);
        names.count = private->download_count;
    } else if (!frame_names_each(frame, size, s->players, packed_frame_inputs(s->game), journal_name, &names) || names.missing) {
        // Every download a frame names is kept until its tick's frame goes: a
        // frame whose bytes aren't there is a bug in this file
        fputs("purr: a tick's journal record names a download the server doesn't have\n", stderr);
        abort();
    }
    if (w.overflow || full.overflow || (private && (private->commands.overflow || private->shards.overflow
        || private->downloads.overflow))) purr_out_of_memory();
    for (uint32_t k = 0; k < 4u; k++) w.data[count_at + k] = (uint8_t)(names.count >> (8u * k));
    s->desc.journal(s->desc.journal_user, tick, w.data, w.size);
    free(w.data);
    free(full.data);
}

bool purr_replay_tick(const uint8_t *record, const uint32_t size, uint32_t *tick)
{
    purr_reader r = {record, size, 0, false};
    *tick = purr_read_u32(&r);
    return !r.failed;
}

// Who a frame's command is from: one of its `players`, or nobody, for the server's own (dispatch_own_commands)
static purr_player_id command_sender(const uint32_t player, const uint32_t players)
{
    return player < players ? purr_player_from_index((int32_t)player) : (purr_player_id){0};
}

// A download a record carries
static const uint8_t *record_download(const uint8_t *record, const uint32_t size, const uint32_t names_at,
                                      const uint32_t number, const uint32_t length)
{
    purr_reader r = {record, size, names_at, false};
    const uint32_t count = purr_read_u32(&r);
    for (uint32_t i = 0; i < count && !r.failed; i++) {
        const uint32_t n = purr_read_u32(&r), bytes = purr_read_u32(&r);
        const uint8_t *data = purr_read_bytes(&r, bytes);
        if (data && n == number && bytes == length) return data;
    }
    return NULL;
}

// Reads a record and runs its tick on `world`: false for bytes that aren't
// one this build can run. `hash` is the server's world's after it.
static bool replay_record(const purr_game *g, void *world, const uint8_t *record, const uint32_t size, const purr_jobs *jobs,
                          uint64_t *server_hash, purr_event_log *heard)
{
    *server_hash = 0;
    if (!g || !world || !record) return false;
    purr_reader head = {record, size, 0, false};
    purr_read_u32(&head);
    const uint32_t frame_size = purr_read_u32(&head);
    const uint8_t *frame = purr_read_bytes(&head, frame_size);
    if (!frame) return false;
    if (g->prepare_pending && g->prepare && g->prepare_pending(world)) g->prepare(world, jobs, NULL, heard);
    const uint32_t names_at = head.at;
    const uint32_t players = purr_game_players(g);
    purr_reader r = {frame, frame_size, 0, false};
    *server_hash = purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    const uint32_t events = parts & FRAME_EVENTS ? purr_read_varint(&r) : 0u;
    if (events > EVENTS_PER_PLAYER * players) return false;
    for (uint32_t i = 0; i < events; i++) {
        uint32_t player, number;
        const uint8_t kind = read_event(&r, &player, &number);
        if (r.failed || player >= players || !apply_event(g, world, kind, player, number)) return false;
    }
    const purr_player_set none = {0};
    const purr_player_set mask = parts & FRAME_INPUTS ? read_players(&r) : none;
    if (parts & FRAME_LATE) read_players(&r);
    uint8_t *input = calloc(1, scratch_size(g)), *scratch = calloc(1, scratch_size(g));
    if (!input || !scratch) purr_out_of_memory();
    bool ok = true;
    if (parts & FRAME_INPUTS) {
        if (packed_frame_inputs(g)) {
            const uint32_t ib_size = (parts & FRAME_AFTER_INPUTS) ? purr_read_varint(&r) : r.size - r.at;
            const uint8_t *ib_data = purr_read_bytes(&r, ib_size);
            ok = ib_data != NULL;
            purr_bits ib = {(uint8_t *)ib_data, ib_size, 0, false};
            for (uint32_t slot = 0; ok && slot <= players; slot++) {
                if (!purr_players_has(&mask, slot)) continue;
                g->world_input(world, slot, scratch);
                g->read_input_delta_bits(&ib, scratch, input);
                if (ib.overflow) { ok = false; break; }
                if (slot == players) g->set_server_input(world, input);
                else g->set_input(world, purr_player_from_index((int32_t)slot), input);
            }
            if (ok && (ib.overflow || (ib.bit + 7u) / 8u != ib_size)) ok = false;
        } else {
            for (uint32_t slot = 0; ok && slot <= players; slot++) {
                if (!purr_players_has(&mask, slot)) continue;
                const uint32_t n = purr_read_varint(&r);
                const uint8_t *bytes = purr_read_bytes(&r, n);
                ok = bytes && g->read_input;
                if (!ok) break;
                if (g->read_input_delta && g->world_input) {
                    g->world_input(world, slot, scratch);
                    ok = g->read_input_delta(bytes, n, scratch, input);
                } else {
                    ok = g->read_input(bytes, n, input);
                }
                if (!ok) break;
                if (slot == players) g->set_server_input(world, input);
                else g->set_input(world, purr_player_from_index((int32_t)slot), input);
            }
        }
    }
    free(input);
    free(scratch);
    if (!ok) return false;
    const uint32_t commands = parts & FRAME_COMMANDS ? purr_read_varint(&r) : 0u;
    if (commands > PURR_COMMANDS_PER_TICK || (commands && (!g->command || !g->command_sequence))) return false;
    for (uint32_t i = 0; i < commands; i++) {
        const uint32_t player = purr_read_varint(&r);
        const uint32_t sequence = purr_read_varint(&r);
        const uint32_t n = purr_read_varint(&r);
        if (r.failed || player > players || !n || n > PURR_COMMAND_LIMIT) return false;
        const uint8_t *data = big_command(n) ? record_download(record, size, names_at, purr_read_varint(&r), n)
                                             : purr_read_bytes(&r, n);
        uint32_t channel = 0;
        if (!data || !g->check_command(data, n, &channel)) return false;
        if (!g->command(world, command_sender(player, players), channel, sequence, data, n)) return false;
    }
    const uint32_t messages = parts & FRAME_SHARD ? purr_read_varint(&r) : 0u;
    if (messages > messages_per_tick(g) + (g->client_state ? PURR_STORED_PER_TICK : 0u)
        || (messages && !takes_messages(g))) return false;
    for (uint32_t i = 0; i < messages; i++) {
        const uint32_t n = purr_read_varint(&r);
        if (r.failed || !n || n > PURR_SHARD_MESSAGE_LIMIT) return false;
        uint32_t number;
        const uint8_t *data = read_message(&r, n, &number);
        if (number) data = record_download(record, size, names_at, number, n);
        if (!data) return false;
        take_message(g, world, data, n);
    }
    if (parts & FRAME_DESTROYED) {
        const uint32_t destroyed = purr_read_varint(&r);
        if (r.failed || destroyed > (r.size - r.at) / 2u) return false;
        for (uint32_t i = 0; i < destroyed; i++) {
            purr_read_varint64(&r);
            purr_read_varint64(&r);
        }
    }
    if (parts & FRAME_LOCAL_EVENTS) purr_read_bytes(&r, purr_read_varint(&r));
    if (r.failed || r.at != r.size) return false;
    purr_engine_of(g)->ticks_settle(); // As in server_tick
    // With `heard`, as the server's own machine's tick records what it sent (tick_run)
    if (heard && g->client_state && g->tick_client_events) {
        purr_event_log *journals = calloc(players, sizeof *journals);
        if (!journals) purr_out_of_memory();
        g->tick_client_events(world, jobs, journals, heard);
        for (uint32_t p = 0; p < players; p++) purr_event_log_free(&journals[p]);
        free(journals);
    } else if (heard && g->tick_events) {
        g->tick_events(world, jobs, heard);
    } else {
        g->tick(world, jobs);
    }
    return true;
}

bool purr_replay(const purr_game *g, void *world, const uint8_t *record, const uint32_t size, const purr_jobs *jobs)
{
    uint64_t expected = 0, got = 0;
    return purr_replay_check(g, world, record, size, jobs, &expected, &got) == PURR_REPLAY_SAME;
}

purr_replay_result purr_replay_check(const purr_game *g, void *world, const uint8_t *record, const uint32_t size,
                                     const purr_jobs *jobs, uint64_t *expected, uint64_t *got)
{
    return purr_replay_heard(g, world, record, size, jobs, NULL, expected, got);
}

purr_replay_result purr_replay_heard(const purr_game *g, void *world, const uint8_t *record, const uint32_t size,
                                     const purr_jobs *jobs, purr_event_log *heard, uint64_t *expected, uint64_t *got)
{
    uint64_t server_hash = 0;
    *got = 0;
    const bool ran = replay_record(g, world, record, size, jobs, &server_hash, heard);
    *expected = server_hash;
    if (!ran) return PURR_REPLAY_UNREADABLE;
    *got = hash_of(g, world, jobs);
    return *got == server_hash ? PURR_REPLAY_SAME : PURR_REPLAY_DIFFERENT;
}

// How long the server has held the time it echoes to a player: from when the
// datagram that said it arrived to now, as it's sent back, in milliseconds.
// The player takes it out of its ping (see measure), which is the network's
// round trip and none of the server's wait for an update or a tick.
static uint32_t held_ms(const purr_server *s, const connection *c)
{
    const double held = clock_of(&s->desc.transports[c->transport], s->now) - c->their_arrived;
    return held > 0.0 ? (held < 60.0 ? (uint32_t)(held * 1000.0 + 0.5) : 60000u) : 0u;
}

static void send_welcome(purr_server *s, connection *c)
{
    uint8_t data[68];
    purr_writer w = {data, sizeof data, 0, false, false};
    header(&w, MSG_WELCOME);
    purr_write_u32(&w, c->nonce);
    purr_write_varint(&w, (uint32_t)(c - s->connections));
    purr_write_u8(&w, (c->local ? 1u : 0u) | (c->snapshot_stream ? 2u : 0u)
                    | (c->sending_rewind ? WELCOME_REWIND : 0u) | (c->sending_edit ? WELCOME_EDIT : 0u)
                    | (c->sending && c->snapshot_events ? WELCOME_EVENTS : 0u)
                    | (s->history_cut ? WELCOME_CUT : 0u));
    purr_write_u32(&w, s->desc.tick_rate);
    purr_write_u32(&w, s->tick);
    // What it's being sent, or nothing yet (number 0): the world comes once it's written back
    purr_write_u32(&w, c->snapshot_tick);
    purr_write_u32(&w, c->sending ? c->snapshot_number : 0u);
    purr_write_u8(&w, c->snapshot_kind);
    purr_write_u32(&w, c->sending ? c->snapshot_size : 0u);
    purr_write_u32(&w, c->sending ? c->chunk_count : 0u);
    purr_write_u16(&w, millis16(s->now));
    purr_write_u16(&w, c->their_time);
    purr_write_u16(&w, (uint16_t)held_ms(s, c));
    purr_write_u64(&w, s->cookies[c - s->connections]);
    purr_write_u16(&w, (uint16_t)c->limit); // The longest datagram either sends the other, which sizes the chunks above
    if (s->history_cut) purr_write_u32(&w, s->history_cut);
    send_packet(&s->desc.transports[c->transport], c->address, &w, &s->traffic);
    c->view_limit = s->tick;
    c->said = millis16(s->now);
    c->said_any = true;
    if (c->sending && c->welcomed_number != c->snapshot_number) { // The first to name this transfer
        c->welcomed_number = c->snapshot_number;
        c->welcomed_said = c->said;
    }
}

// A projected transfer under SPARE_LEAST chunks has no spares, and a chunk of it that's lost is otherwise sent again
// only once it should have been acknowledged (resend_after), a round trip and a half: for a streamed repair, which
// is a datagram, each loss put the player's confirmed world that much further behind. So to a player whose network
// loses datagrams its chunks go in several, the further copies in the updates after, the chunks that went in the
// fewest first, and in no more bytes than ticks' copies may take of a datagram (FRAME_COPIES_ROOM a tick, which no
// tick's copies are taking: no SERVER goes meanwhile). One acknowledged gets none.
// How many: as many as a tick goes in, once its SERVERs' loss is counted and takes more than ticks always have
// (servers_read); and, as no SERVER goes between a stream's repairs for that to count, FRAME_COPIES more than a
// chunk went in that had to be sent again when it should have been acknowledged, which shows it lost in all of
// them (FRAME_COPIES_MOST at most; one such chunk of a transfer says so, and a count that finds no loss to speak of
// takes it back). A player that loses none has one datagram a chunk, as before.
static uint8_t chunk_copies_for(const connection *c)
{
    if (c->reliable) return 1u;
    const uint8_t counted = c->loss_counted && c->frame_copies > FRAME_COPIES ? c->frame_copies : 1u;
    return counted > c->copies_most ? counted : c->copies_most;
}

static void send_chunks(purr_server *s, connection *c)
{
    const double again = resend_after(c->rtt_ms, c->reliable);
    const uint32_t part = c->part;
    uint32_t sent = 0;
    const uint8_t copies = chunk_copies_for(c);
    uint8_t fewest = UINT8_MAX; // The datagrams the chunk it lacks that went in the fewest went in
    for (uint32_t i = c->chunk_ack; c->chunk_copies && i < c->chunk_count; i++) {
        if (!c->chunk_had[i] && c->chunk_copies[i] < fewest) fewest = c->chunk_copies[i];
    }
    if (c->chunk_copies && c->copy_tick != s->tick) {
        c->copy_tick = s->tick;
        const uint32_t more = c->copy_room + FRAME_COPIES_ROOM(c->limit);
        c->copy_room = more < part ? more : part;
    }
    for (uint32_t i = c->chunk_ack; i < c->chunk_count && sent < CHUNKS_PER_UPDATE; i++) {
        if (c->chunk_had[i]) continue;
        const uint32_t from = i * part;
        const uint32_t size = c->snapshot_size - from < part ? c->snapshot_size - from : part;
        if (c->chunk_sent[i] > 0.0 && s->now - c->chunk_sent[i] < again) {
            // Later chunks prove the receiver reached this burst. Recover one
            // hole promptly; reordering can cost at most one extra copy here.
            if (c->chunk_copies && c->chunk_copies[i] == fewest && fewest < copies && c->copy_room >= size) {
                c->copy_room -= size;
            } else if (c->snapshot_kind < SEND_CLIENT_WORLD || c->chunk_fast[i] || i + 1u >= c->chunk_top) {
                continue;
            } else {
                c->chunk_fast[i] = 1;
            }
        } else if (c->chunk_copies && c->chunk_sent[i] > 0.0 && c->chunk_copies[i] >= copies && !c->copies_raised) {
            c->copies_raised = true;
            const uint32_t more = copies + FRAME_COPIES;
            c->copies_most = (uint8_t)(more < FRAME_COPIES_MOST ? more : FRAME_COPIES_MOST);
        }
        if (c->chunk_copies && c->chunk_copies[i] < UINT8_MAX) c->chunk_copies[i]++;
        purr_writer w = {s->packet, c->limit, 0, false, false};
        authenticated_header(&w, MSG_CHUNK, s->cookies[c - s->connections], c->nonce);
        const bool repair = c->snapshot_kind >= SEND_CLIENT_REPAIR;
        if (repair) {
            const bool multi = c->chunk_count > 1u;
            const uint8_t flags = (uint8_t)((c->snapshot_kind - SEND_CLIENT_REPAIR + 1u)
                | (c->snapshot_stream ? CHUNK_REPAIR_STREAM : 0u)
                | (multi ? CHUNK_MULTI : 0u)
                | (i > 0u ? CHUNK_HAS_INDEX : 0u));
            purr_write_u8(&w, flags);
            purr_write_varint(&w, c->snapshot_number);
            purr_write_varint(&w, c->snapshot_tick);
            if (multi) purr_write_varint(&w, c->snapshot_size);
            if (i > 0u) purr_write_varint(&w, i);
            purr_write_bytes(&w, c->snapshot + from, size);
            if (c->snapshot_tick > c->view_limit) c->view_limit = c->snapshot_tick;
        } else {
            purr_write_u8(&w, 0u);
            purr_write_u32(&w, c->snapshot_number);
            purr_write_u32(&w, i);
            purr_write_u16(&w, (uint16_t)size);
            purr_write_bytes(&w, c->snapshot + from, size);
        }
        send_packet(&s->desc.transports[c->transport], c->address, &w, &s->traffic);
        if (c->chunk_sent[i] <= 0.0) c->chunks_gone++;
        c->chunk_sent[i] = s->now > 0.0 ? s->now : 1e-9;
        sent++;
    }
    // A block's spares, once, as soon as each of its chunks has gone once (they first go in order): over the
    // update's chunks, so a block and its spares go together
    while (c->spare_group && c->chunk_ack < c->chunk_count && c->spares_gone * SPARE_BLOCK < c->chunk_count) {
        const uint32_t first = c->spares_gone * SPARE_BLOCK;
        const uint32_t count = c->chunk_count - first < SPARE_BLOCK ? c->chunk_count - first : SPARE_BLOCK;
        if (c->chunks_gone < first + count) break;
        c->spares_gone++;
        const uint32_t stride = (count + c->spare_group - 1u) / c->spare_group;
        for (uint32_t group = 0; group < stride; group++) {
            uint8_t spare[CHUNK] = {0};
            for (uint32_t i = first + group; i < first + count; i += stride) {
                const uint32_t from = i * part;
                const uint32_t size = c->snapshot_size - from < part ? c->snapshot_size - from : part;
                for (uint32_t k = 0; k < size; k++) spare[k] ^= c->snapshot[from + k];
            }
            purr_writer w = {s->packet, c->limit, 0, false, false};
            authenticated_header(&w, MSG_SPARE, s->cookies[c - s->connections], c->nonce);
            purr_write_u32(&w, c->snapshot_number);
            purr_write_u32(&w, first);
            purr_write_u8(&w, (uint8_t)stride);
            purr_write_u8(&w, (uint8_t)group);
            purr_write_bytes(&w, spare, part);
            send_packet(&s->desc.transports[c->transport], c->address, &w, &s->traffic);
        }
    }
}

typedef struct server_packet_meta {
    uint32_t flags_at;
    uint32_t said_from;
    uint32_t pieces_at;
    uint8_t sflags;
    bool has_newest;
    bool sent_waited;
    int32_t waited;
    uint32_t upload_done;
    uint32_t upload_pub;
} server_packet_meta;

static void start_server_packet(const purr_server *s, const connection *c, purr_writer *w, const uint16_t said,
                                const bool echo_ok, server_packet_meta *m)
{
    *w = (purr_writer){s->packet, c->limit, 0, false, false};
    authenticated_header(w, MSG_SERVER, s->cookies[c - s->connections], c->nonce);
    say_reliable(w, &s->desc.transports[c->transport], c->address);
    purr_write_u16(w, said);
    purr_write_u16(w, c->their_time);
    const uint32_t held = held_ms(s, c);
    const int32_t waited = c->waited_known ? c->waited : WAIT_UNKNOWN;
    const bool send_waited = !c->waited_acked_valid || !c->waited_known || waited != c->waited_acked;
    const uint32_t up_pub = c->upload_done ? upload_done_published(s, c) : 0u;
    const bool send_upload = s->game->command && (c->upload_number
        || (c->upload_done && (c->upload_done != c->upload_done_acked || up_pub != c->upload_done_acked_pub)));
    const bool has_newest = c->newest_input > 0
        && c->input_tick[(c->newest_input - 1u) % s->w.inputs] == c->newest_input - 1u;
    const uint8_t sflags = (uint8_t)((held ? SERVER_HAS_HELD : 0u)
        | (s->owes ? SERVER_OWES : 0u)
        | (send_upload ? SERVER_HAS_UPLOAD : 0u)
        | (send_waited ? SERVER_HAS_WAITED : 0u)
        | (echo_ok ? SERVER_ECHO_OK : 0u)
        | (echo_ok && has_newest ? SERVER_HAS_INPUT_BASE : 0u));
    *m = (server_packet_meta){
        .flags_at = w->size,
        .sflags = sflags,
        .has_newest = has_newest,
        .sent_waited = send_waited && c->waited_known,
        .waited = waited,
        .upload_done = send_upload && !c->upload_number ? c->upload_done : 0u,
        .upload_pub = send_upload && !c->upload_number ? up_pub : 0u,
    };
    purr_write_u8(w, sflags);
    if (held) purr_write_varint(w, held);
    if (s->owes) purr_write_varint(w, s->owes);
    m->said_from = w->size;
    purr_write_varint(w, s->tick);
    write_signed(w, (int32_t)(c->newest_input - s->tick)); // The newest input it has
    if (send_waited) write_signed(w, waited); // ...and how long they waited for the ticks it last ran (note_wait)
    // What it has of the player's upload, in a game with commands: the
    // chunks of one on its way (as a CLIENT says a world's), or that the
    // last came whole, and its download's number once it's published
    if (send_upload) {
        if (c->upload_number) {
            uint32_t ack;
            uint64_t mask;
            chunks_had(c->upload_have, c->upload_chunks, &ack, &mask);
            purr_write_u8(w, UPLOAD_PART);
            purr_write_varint(w, c->upload_number);
            purr_write_varint(w, ack);
            purr_write_u64(w, mask);
        } else {
            purr_write_u8(w, UPLOAD_WHOLE);
            purr_write_varint(w, c->upload_done);
            purr_write_varint(w, up_pub);
        }
    }
    m->pieces_at = w->size;
}

// Chunks of the big command on its way down to `c`: the lowest published one
// it needs and hasn't said it has all of (next_download), paced
// (COMMAND_CHUNKS_PER_UPDATE), each again once it should have been
// acknowledged. When that one is its own, nothing is sent: it has the bytes,
// is told the number (start_server_packet), and the next waits for it to say
// so. One begun is sent to its end, whatever becomes of it (forget_published).
static void send_downloads(purr_server *s, connection *c)
{
    if (!c->download_number) {
        const published *next = next_download(s, c);
        if (!next || own_upload(c, (uint32_t)(c - s->connections), next)) return;
        c->download_sent = calloc(chunks_of(next->size, c->part), sizeof *c->download_sent);
        if (!c->download_sent) return;
        c->download_number = next->number;
        c->download_ack = 0;
        c->download_mask = 0;
    }
    const published *p = published_by_number(s, c->download_number);
    if (!p) {
        stop_download(c);
        return;
    }
    const double again = resend_after(c->rtt_ms, c->reliable);
    const uint32_t part = c->part;
    const uint32_t chunks = chunks_of(p->size, part);
    uint32_t sent = 0;
    for (uint32_t i = c->download_ack; i < chunks && sent < COMMAND_CHUNKS_PER_UPDATE; i++) {
        if (i > c->download_ack && i - c->download_ack <= 64u && (c->download_mask >> (i - c->download_ack - 1u) & 1u)) continue;
        if (c->download_sent[i] > 0.0 && s->now - c->download_sent[i] < again) continue;
        const uint32_t from = i * part;
        const uint32_t size = p->size - from < part ? p->size - from : part;
        purr_writer w = {s->packet, c->limit, 0, false, false};
        authenticated_header(&w, MSG_DOWNLOAD, s->cookies[c - s->connections], c->nonce);
        purr_write_varint(&w, p->number);
        purr_write_varint(&w, p->size);
        purr_write_varint(&w, i);
        purr_write_u16(&w, (uint16_t)size);
        purr_write_bytes(&w, p->data + from, size);
        send_packet(&s->desc.transports[c->transport], c->address, &w, &s->traffic);
        c->download_sent[i] = s->now > 0.0 ? s->now : 1e-9;
        sent++;
    }
}

// A piece's own bytes in a SERVER: how many ticks before the packet's its
// tick is and whether it's without what came early (early_brief), its frame's
// size, and which piece of it, when it has several.
static uint32_t piece_header(const purr_server *s, const uint32_t part, const uint32_t tick, const uint32_t size)
{
    return varint_size((s->tick - tick) << 1u) + varint_size(size) + (size > part ? varint_size((size - 1u) / part) : 0u);
}

// A tick's bytes in SERVERs, its pieces' own with it, in pieces of `part` bytes (a connection's)
static uint32_t frame_pieces_bytes(const purr_server *s, const uint32_t part, const uint32_t tick, const uint32_t size)
{
    return size + piece_header(s, part, tick, size) * ((size + part - 1u) / part);
}

// Whether its last CLIENT said it has `tick` (frames_had)
static bool frame_said_had(const connection *c, const uint32_t tick)
{
    return tick >= c->frame_ack && tick - c->frame_ack < FRAMES_SAID && (c->frame_mask >> (tick - c->frame_ack) & 1u);
}

// Whether a tick the player hasn't said it has goes in this update's datagrams, and why:
enum {
    FRAME_STAYS, // It went as often as ticks go, and nothing says it was lost
    FRAME_FIRST, // It never went whole
    FRAME_LOST,  // The player read a datagram of an update after the one its last went in, and said then that it
                 // hasn't it: that one was lost, and the ones before it. Only of the ticks a CLIENT speaks of,
                 // which a client keeps whatever it's doing; a datagram that came that far out of order makes
                 // this a copy too many
    FRAME_COPY,  // It went in fewer datagrams than ticks go in (connection.frame_copies): once more, where there's room
                 // (send_frames)
    FRAME_AGAIN, // Nothing was heard of it for as long as an acknowledgement takes
};
static int frame_goes(const purr_server *s, const connection *c, const uint32_t tick, const sent_mark *mark, const double again)
{
    if (mark->tick != tick || mark->at <= 0.0) return FRAME_FIRST;
    const uint32_t kept = windows_for(s->desc.tick_rate).history; // What a client keeps ahead, however long the server's history
    const bool spoken_of = tick - c->frame_ack < (kept < FRAMES_SAID ? kept : FRAMES_SAID);
    if (spoken_of && c->heard_any && (int16_t)(uint16_t)(c->heard_said - mark->said) > 0) return FRAME_LOST;
    if (!c->reliable && mark->sends < c->frame_copies + (early_has_brief(c, tick) && c->early_twice ? 1u : 0u)) return FRAME_COPY;
    return s->now - mark->at >= again ? FRAME_AGAIN : FRAME_STAYS;
}

// A SERVER with no piece of a tick in it goes no more than once a tick when it says nothing the last one didn't: the
// same echo of the player's time (a CLIENT came since: it is answered at once, as ever), and the same after the
// times (its tick, the newest input, the inputs' wait, the upload). An update that comes sooner sends nothing. And
// a player answers what a SERVER changed, not the SERVER (client_receive, send_client). Without both a server sent
// every player one every update, and each player answered each, so a server or a player with no frame cap sent
// thousands a second where the game ticks 30 times. What it says is from `said_from` to `count_at`, its count of
// pieces; `pieces`: one goes whatever it says. Remembers what goes.
static bool server_said_nothing_new(const purr_server *s, connection *c, const purr_writer *w,
                                    const server_packet_meta *m, const bool pieces)
{
    const uint32_t size = m->pieces_at - m->said_from;
    const uint8_t said_flags = (uint8_t)(m->sflags & (SERVER_HAS_UPLOAD | SERVER_HAS_WAITED));
    const double every = s->desc.tick_rate ? 0.99 / (double)s->desc.tick_rate : 0.0;
    if (!pieces && c->their_time == c->server_echoed && said_flags == c->server_said_flags
        && size == c->server_said_size && memcmp(w->data + m->said_from, c->server_said, size) == 0
        && s->now - c->server_sent_at < every) return true;
    c->server_said_size = size <= SERVER_SAID_MOST ? (uint8_t)size : 0u;
    if (size <= SERVER_SAID_MOST) memcpy(c->server_said, w->data + m->said_from, size);
    c->server_said_flags = said_flags;
    c->server_echoed = c->their_time;
    c->server_sent_at = s->now;
    return false;
}

static void finish_server_packet(purr_server *s, const server_packet_meta *m, const uint32_t pieces)
{
    if (pieces < 3u) s->packet[m->flags_at] |= (uint8_t)(pieces << SERVER_PIECES_SHIFT);
    else s->packet[m->pieces_at] = (uint8_t)pieces;
}

// Datagrams an update sends a player its ticks in, at the most: a split world's have the messages of its border too
static uint32_t frame_packets(const purr_game *g)
{
    return PACKETS_PER_UPDATE + (g->shards ? COMMAND_CHUNKS_PER_UPDATE : 0u);
}

// The ticks it lacks, in pieces, as many packets as it takes (up to a limit):
// each in a few datagrams in a row, then only once it's shown lost or nothing
// is heard of it (frame_goes).
static void send_frames(purr_server *s, connection *c)
{
    if (mirrors(s, c)) { // It has every tick: the server's world is its own. Its times, inputs' wait and uploads
        c->view_limit = s->tick;
        c->frame_ack = s->tick;
        c->frame_mask = 0;
        c->catching_up = false;
        purr_writer w;
        server_packet_meta meta;
        start_server_packet(s, c, &w, millis16(s->now), false, &meta);
        if (server_said_nothing_new(s, c, &w, &meta, false)) return;
        send_packet(&s->desc.transports[c->transport], c->address, &w, &s->traffic);
        return;
    }
    // Too far behind for the ticks kept: the whole world again. One catching
    // up with the world it was sent has them all kept for it (keep_needed).
    if (!c->catching_up && s->tick - c->frame_ack >= s->w.history) {
        want_whole(s, c, WHOLE_WORLD);
        return;
    }
    c->view_limit = s->tick;
    // Caught up with the world it was sent: from here, a player that falls
    // behind gets the world again, rather than the server keeping every tick
    if (c->catching_up && s->tick - c->frame_ack <= windows_for(s->desc.tick_rate).history / 2u) c->catching_up = false;
    const stored_frame *frames = c->client_frames ? c->client_frames : s->frames;
    const double again = resend_after(c->rtt_ms, c->reliable);
    const purr_transport *t = &s->desc.transports[c->transport];
    const uint16_t new_said = millis16(s->now);
    said_mark *existing = NULL;
    for (uint32_t i = 0; c->said_marks && i < SAID_KEPT; i++) {
        if (c->said_marks[i].used && c->said_marks[i].said == new_said) {
            existing = &c->said_marks[i];
            break;
        }
    }
    const bool echo_ok = new_said != 0 && !existing;
    purr_writer w;
    server_packet_meta meta;
    const uint32_t most = frame_packets(s->game);
    uint32_t pieces = 0;
    uint32_t packets = 0;
    start_server_packet(s, c, &w, new_said, echo_ok, &meta);
    const uint16_t said_before = c->said;
    c->said = new_said;
    c->said_any = true;
    // What has to go now (frame_goes), and so the room this update's datagram
    // has beside it for ticks' further copies: they never make another
    // datagram, nor take more than a quarter of one, so ticks too big for
    // that go once, as they did when what a player lacked didn't fit a datagram
    const uint32_t limit = c->limit, part = c->part;
    uint32_t needed = w.size + 1u; // Reserve 1 byte in case >= 3 pieces need a count byte
    for (uint32_t tick = c->frame_ack; tick < s->tick && needed <= limit; tick++) {
        const stored_frame *f = &frames[tick % s->w.history];
        if (frame_said_had(c, tick) || f->tick != tick || !f->size) continue;
        const int goes = frame_goes(s, c, tick, &c->frame_sent[tick % s->w.history], again);
        if (goes == FRAME_STAYS || goes == FRAME_COPY) continue;
        uint32_t size = f->size;
        early_brief(c, tick, goes == FRAME_FIRST ? 0u : 1u, false, &size);
        needed += frame_pieces_bytes(s, part, tick, size - FRAME_HASH_KEPT);
    }
    uint32_t room = needed <= limit ? limit - needed : 0u;
    if (room > FRAME_COPIES_ROOM(limit)) room = FRAME_COPIES_ROOM(limit);
    // The room goes to the newest ticks first, which went least: a tick's second datagram is worth more than
    // an older one's fourth, and where they don't all fit the older ones' would hold every newer one's back.
    // Of the last FRAMES_SAID ticks only: an older one the player hasn't is no datagram's loss
    uint64_t copying = 0; // Bit i: the tick i before the last one made
    for (uint32_t i = 0; i < FRAMES_SAID && i < s->tick - c->frame_ack && room; i++) {
        const uint32_t tick = s->tick - 1u - i;
        const stored_frame *f = &frames[tick % s->w.history];
        if (frame_said_had(c, tick) || f->tick != tick || !f->size) continue;
        const sent_mark *mark = &c->frame_sent[tick % s->w.history];
        if (frame_goes(s, c, tick, mark, again) != FRAME_COPY) continue;
        uint32_t size = f->size;
        early_brief(c, tick, mark->sends, true, &size);
        const uint32_t bytes = frame_pieces_bytes(s, part, tick, size - FRAME_HASH_KEPT);
        if (bytes > room) continue;
        room -= bytes;
        copying |= 1ull << i;
    }
    for (uint32_t tick = c->frame_ack; tick < s->tick && packets < most; tick++) {
        if (frame_said_had(c, tick)) continue;
        sent_mark *mark = &c->frame_sent[tick % s->w.history];
        const stored_frame *f = &frames[tick % s->w.history];
        const uint8_t *fbytes = stored_frame_bytes(f);
        if (f->tick != tick || !fbytes) continue;
        const int goes = frame_goes(s, c, tick, mark, again);
        if (goes == FRAME_STAYS) continue;
        if (goes == FRAME_COPY && !(s->tick - 1u - tick < FRAMES_SAID && (copying >> (s->tick - 1u - tick) & 1u))) continue;
        const bool sent = mark->tick == tick;
        // Lost in as many datagrams as ticks go in: the next go in one more, until the loss is measured again
        if (goes == FRAME_LOST && !mark->lost && mark->sends >= c->frame_copies && c->frame_copies < FRAME_COPIES_MOST) {
            c->frame_copies++;
        }
        uint32_t whole = f->size;
        const uint8_t *brief = early_brief(c, tick, goes == FRAME_FIRST ? 0u : mark->sends, goes == FRAME_COPY, &whole);
        if (brief) fbytes = brief;
        const uint32_t total = whole - FRAME_HASH_KEPT, count = (total + part - 1u) / part;
        uint32_t k = sent ? mark->next : 0u;
        for (; k < count && packets < most; k++) {
            const uint32_t from = k * part;
            const uint32_t size = total - from < part ? total - from : part;
            const uint32_t extra = pieces == 2u ? 1u : 0u;
            if (w.size + extra + piece_header(s, part, tick, total) + size > limit || pieces == 255u) {
                finish_server_packet(s, &meta, pieces);
                send_packet(t, c->address, &w, &s->traffic);
                c->servers_sent++;
                packets++;
                if (packets == most) break;
                start_server_packet(s, c, &w, new_said, echo_ok, &meta);
                pieces = 0;
            }
            if (pieces == 2u) {
                memmove(s->packet + meta.pieces_at + 1u, s->packet + meta.pieces_at, w.size - meta.pieces_at);
                s->packet[meta.pieces_at] = 0;
                w.size++;
                s->packet[meta.flags_at] |= (uint8_t)(3u << SERVER_PIECES_SHIFT);
            }
            purr_write_varint(&w, (s->tick - tick) << 1u | (brief ? 1u : 0u));
            purr_write_varint(&w, total);
            if (count > 1) purr_write_varint(&w, k);
            purr_write_bytes(&w, fbytes + FRAME_HASH_KEPT + from, size);
            pieces++;
        }
        const uint8_t sends = sent ? mark->sends : 0u;
        *mark = (sent_mark){.tick = tick, .at = k == count ? (s->now > 0.0 ? s->now : 1e-9) : 0.0,
                            .next = k == count ? 0u : k, .said = c->said,
                            .sends = (uint8_t)(k == count && sends < UINT8_MAX ? sends + 1u : sends),
                            .lost = (sent && mark->lost) || goes == FRAME_LOST};
    }
    finish_server_packet(s, &meta, pieces);
    // One at the least, for the times and its inputs' wait: unless nothing went, and it would say nothing new
    if (server_said_nothing_new(s, c, &w, &meta, pieces || packets)) {
        c->said = said_before; // No datagram says this update's time
        return;
    }
    if (packets < most) {
        early_tell(s, c, &w);
        send_packet(t, c->address, &w, &s->traffic);
        c->servers_sent++;
    }
    if (existing) {
        existing->sent = c->servers_sent;
    } else {
        c->said_marks[c->said_next++ % SAID_KEPT] = (said_mark){
            .said = c->said,
            .used = true,
            .echo_ok = echo_ok,
            .has_newest = meta.has_newest,
            .has_waited = meta.sent_waited,
            .sent = c->servers_sent,
            .tick = s->tick,
            .newest_input = c->newest_input,
            .upload_done = meta.upload_done,
            .upload_pub = meta.upload_pub,
            .waited = meta.waited,
        };
    }
}

purr_server *purr_server_create(const purr_server_desc *desc, const double now)
{
    if (!desc || !desc->game || purr_game_players(desc->game) > PURR_PLAYERS_MOST
        || (desc->game->uses_finish && !desc->game->ended)
        || !frame_capacity(desc->game) || (desc->game->client_state
        && (!desc->game->load_client_state || !desc->game->client_hash
            || (desc->game->command && !desc->game->command_runs)
            || (desc->game->tick_client_events && !desc->game->check_client_events)))) return NULL;
    for (uint32_t i = 0; i < sizeof desc->transports / sizeof desc->transports[0]; i++) {
        if (desc->transports[i].send && !input_goes(desc->game, &desc->transports[i])) return NULL;
    }
    purr_server *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->desc = *desc;
    s->game = desc->game;
    s->stored.host = desc->store; // The host's own store, where it keeps one, in place of io's files
    const purr_game *g = s->game;
    if (s->desc.tick_rate == 0) s->desc.tick_rate = g->tick_rate ? g->tick_rate : 60u;
    s->w = windows_for(s->desc.tick_rate);
    s->players = purr_game_players(g);
    s->connections = calloc(s->players, sizeof *s->connections);
    s->events = calloc((size_t)EVENTS_PER_PLAYER * s->players, sizeof *s->events);
    s->changes = calloc((size_t)CHANGES_PER_PLAYER * s->players, sizeof *s->changes);
    s->numbers = calloc(s->players, sizeof *s->numbers);
    s->cookies = calloc(s->players, sizeof *s->cookies);
    s->identities = calloc(s->players, sizeof *s->identities);
    s->digests = calloc(s->players, sizeof *s->digests);
    s->away_since = calloc(s->players, sizeof *s->away_since);
    s->kicks = calloc(s->players, sizeof *s->kicks);
    s->ban_messages = calloc(s->players, sizeof *s->ban_messages);
    s->handover = malloc(handover_capacity(s->players));
    s->frames = calloc(s->w.history, sizeof *s->frames);
    s->published = calloc(PUBLISHED_MOST, sizeof *s->published);
    s->published_room = PUBLISHED_MOST;
    s->world = calloc(1, g->world_size);
    s->frame = malloc(2u * (size_t)frame_capacity(g));
    s->packet = malloc(PURR_NET_MTU);
    s->input = calloc(1, (size_t)g->input_size + g->max_input_bytes + 1u);
    s->packed = malloc((size_t)g->max_input_bytes + 1u);
    s->server_last = malloc((size_t)g->max_input_bytes + 1u);
    s->scratch = calloc(1, scratch_size(g));
    if (!s->connections || !s->events || !s->changes || !s->numbers || !s->cookies || !s->identities || !s->digests || !s->away_since || !s->kicks || !s->handover
        || !s->ban_messages || !s->frames || !s->published || !s->world || !s->frame || !s->packet || !s->input || !s->packed
        || !s->server_last || !s->scratch) {
        purr_server_destroy(s);
        return NULL;
    }
    const float dt = desc->dt > 0.0f ? desc->dt : 1.0f / (float)s->desc.tick_rate;
    // A match's seed, in a game that has one: from the system where the host
    // has it to give, so no two matches go the same, or else the one the host
    // picked; 31 bits, as Time.seed is
    s->seed = desc->seed & 0x7FFFFFFFu;
    if (!desc->world && g->seeded) {
        s->seed = desc->seed;
        if (desc->entropy) {
            const uint64_t entropy = desc->entropy();
            s->seed = (uint32_t)(entropy ^ (entropy >> 32));
        }
        s->seed &= 0x7FFFFFFFu;
    }
    if (desc->world) {
        g->copy_world(s->world, desc->world);
        // What the host's own run of the start asked (a sharded world's root), as the server's own start's would be
        if (desc->asked && g->stored) purr_storage_take(&s->storage, desc->asked);
        // A match it goes on with: what its tasks waited for from the store was on its way to another server, or one
        // that stopped, and is asked again with the first tick's
        if (g->stored_again) {
            purr_engine_of(g)->storage_bind(s->world, &s->storage);
            g->stored_again(s->world);
            purr_engine_of(g)->storage_unbind(s->world);
        }
    } else {
        // What the match's start asks of the store (its EarlySpawned handlers) is the first tick's to carry out, before
        // what that tick asks
        if (g->stored) purr_engine_of(g)->storage_bind(s->world, &s->storage);
        // With a player on this machine, what the start sent is kept for its local handlers (hear_start)
        if (g->start_events && desc->local_first) g->start_events(s->world, dt, desc->start, s->seed, &s->start_heard);
        else g->start(s->world, dt, desc->start, s->seed);
        if (g->stored) purr_engine_of(g)->storage_unbind(s->world);
    }
    // A resumed world or the startup handlers can already have finished.
    if (g->uses_finish) s->ended = g->ended(s->world);
    s->dt = dt;
    s->start_kind = desc->world ? START_UNKNOWN : desc->start ? START_GIVEN : START_MAIN;
    if (s->start_kind == START_GIVEN) {
        s->start = malloc(g->start_size ? g->start_size : 1u);
        if (s->start) memcpy(s->start, desc->start, g->start_size);
        else s->start_kind = START_UNKNOWN;
    }
    if (desc->world) s->present = desc->players;
    if (desc->world) s->joining = desc->joining;
    s->present_until = now + PRESENT_SECONDS;
    for (uint32_t i = 0; desc->world && i < s->players; i++) {
        if (purr_players_has(&desc->leaving, i)) { // Gone with the last server
            add_event(s, EVENT_LEAVE, i);
            s->away_since[i] = now > 0.0 ? now : 1e-9;
        }
        if (desc->digests) s->digests[i] = desc->digests[i];
        if (desc->identities) memcpy(s->identities[i], desc->identities[i], 32);
    }
    // Who had a number is known by its digest, so whoever is given one with none is somebody new. In a match saved
    // with nobody's, the numbers are all there is to go by: whoever has one is taken to be who had it.
    s->replaced = desc->replaced;
    for (uint32_t i = 0; desc->world && !desc->saved && i < s->players; i++) if (!s->digests[i]) purr_players_add(&s->replaced, i);
    // The bans it goes on with: of slots someone played in
    for (uint32_t i = 0; desc->world && i < s->players; i++) {
        if (!purr_players_has(&desc->banned, i) || !s->digests[i]) continue;
        purr_players_add(&s->banned, i);
        if (desc->ban_messages) copy_message(s->ban_messages[i], desc->ban_messages[i], PURR_MESSAGE_BYTES - 1u);
    }
    s->closed = desc->closed;
    s->now = now;
    s->started = !desc->wait_for_first;
    s->clock_start = now;
    s->owed.behind_since = -1.0;
    s->random = purr_hash(&s, sizeof s) ^ purr_hash(&now, sizeof now);
    uint64_t cookie_entropy = 0;
    for (uint32_t i = 0; i < sizeof s->cookie_key; i += 8u) {
        const uint64_t secret = desc->entropy ? desc->entropy() : next_random(&s->random);
        cookie_entropy |= secret;
        memcpy(s->cookie_key + i, &secret, sizeof secret);
    }
    if (desc->entropy && !cookie_entropy) { // An advertised system RNG failed; do not issue predictable credentials.
        purr_server_destroy(s);
        return NULL;
    }
    return s;
}

static void discard_preparation(purr_server *s)
{
    purr_preparation_free(s->preparation);
    s->preparation = NULL;
    purr_event_log_free(&s->preparation_events);
    s->prepared_kept = 0;
    for (uint32_t p = 0; s->preparation_journals && p < s->players; p++) purr_event_log_free(&s->preparation_journals[p]);
    free(s->preparation_journals);
    s->preparation_journals = NULL;
}

void purr_server_destroy(purr_server *s)
{
    if (!s) return;
    land(s);
    let_go_settle(s);
    free(s->early);
    free(s->early_bits);
    early_ready_free(s);
    free(s->early_sure);
    free(s->early_allowed);
    free(s->slot_at);
    free(s->repair_starts);
    free(s->flight);
    purr_profile_free(&s->flight_profile);
    purr_engine_of(s->game)->storage_unbind(s->world);
    // What was asked of the store is still carried out, but what loads and listings would find, which no tick will
    // take: a server that stops cleanly loses no save its ticks made, nor one its start or a preparation asked for
    if (s->held.count) purr_storage_send(&s->stored, &s->held, s->desc.io, false);
    purr_storage_send(&s->stored, &s->storage, s->desc.io, false);
    purr_storage_finish(&s->stored);
    purr_storage_free(&s->storage);
    purr_storage_free(&s->held);
    discard_preparation(s);
    purr_skipped_free(&s->skipped);
    purr_event_log_free(&s->skipped_run);
    free_commands(&s->own);
    for (uint32_t i = 0; s->connections && i < s->players; i++) {
        connection *c = &s->connections[i];
        if (!c->used) continue;
        send_bye(s, c->transport, c->address, s->cookies[i], c->nonce);
        free_connection(s, c);
    }
    // A goodbye can be lost: a match that ended says so where its players
    // would meet to take it over, so that none does (host migration)
    for (uint32_t i = 0; i < 2; i++) {
        const purr_transport *t = &s->desc.transports[i];
        if (s->ended && t->end) t->end(t->self);
        if (t->close) t->close(t->self);
    }
    for (uint32_t i = 0; s->frames && i < s->w.history; i++) {
        free(s->frames[i].data);
        free_world(s->game, s->frames[i].world);
        free(s->frames[i].world);
    }
    free(s->frames);
    if (s->published) free_published(s);
    free(s->published);
    free_world(s->game, s->world);
    free(s->world);
    free(s->frame);
    free(s->packet);
    free(s->input);
    free(s->start);
    purr_event_log_free(&s->start_heard);
    free(s->scratch);
    free(s->received_inputs.data);
    free(s->carried.data);
    free_server_tick_scratch(s);
    free(s->packed);
    free(s->server_last);
    free(s->connections);
    free(s->events);
    free(s->numbers);
    free(s->cookies);
    free(s->identities);
    free(s->digests);
    free(s->away_since);
    free(s->changes);
    free(s->kicks);
    free(s->ban_messages);
    free(s->handover);
    for (uint32_t i = 0; i < s->injected_count; i++) free(s->injected[i].data);
    free(s->injected);
    read_room_free(&s->read_rooms);
    free(s);
}

// The joins and leaves a world of this match may not have yet, in order, each with the tick that has it: whoever takes
// the match over goes on from the last tick it verified, which may be from before a player the record says is in it
// joined, or before one it doesn't left. The last ones that ran, then those the next tick will, then, of no tick yet,
// the joins of players who are let in and haven't written back (greet).
static void write_changes(const purr_server *s, purr_writer *w)
{
    purr_player_set coming = s->joining;
    uint32_t count = 0, first = 0;
    while (first < s->change_count && s->tick - s->changes[first].tick > s->w.history * HISTORY_MOST) first++;
    count = s->change_count - first;
    for (uint32_t i = 0; i < s->event_count; i++) count += s->events[i][0] != EVENT_NUMBER;
    for (uint32_t i = 0; i < s->players; i++) {
        if (s->connections[i].used && !s->connections[i].greeted && !purr_players_has(&s->present, i)) purr_players_add(&coming, i);
        count += purr_players_has(&coming, i);
    }
    purr_write_varint(w, count);
    for (uint32_t i = first; i < s->change_count; i++) write_change(w, s->changes[i].kind, s->changes[i].player, s->changes[i].tick);
    for (uint32_t i = 0; i < s->event_count; i++) {
        const uint32_t player = s->events[i][1];
        if (s->events[i][0] == EVENT_NUMBER) continue;
        write_change(w, join_kind(s, (uint8_t)s->events[i][0], player), player, s->tick);
    }
    for (uint32_t i = 0; i < s->players; i++) {
        if (purr_players_has(&coming, i)) write_change(w, join_kind(s, EVENT_JOIN, i), i, NO_TICK);
    }
}

// Host migration: what a player needs to take the match over when the server
// goes, or to join the one who did, every update while it's new, and every
// HANDOVER_EVERY after. The record is the server's own player (plus one; 0 for
// none), whether the match is open, the room's code and key, who's in the
// match and each one's digest, who's banned, with each one's digest and
// message (its length and bytes), and who was in it and left, with theirs, so
// they're themselves when they come back, and the joins and leaves the world it's taken over from may not have
// (write_changes). It goes in parts of a datagram each, as a match
// of many players has more digests than one holds: each part says the
// record's version and size, and which part it is.
static void write_handover(const purr_server *s, purr_writer *w)
{
    purr_player_set in_match = s->present;
    for (uint32_t i = 0; i < s->players; i++) if (purr_players_has(&s->joining, i)) purr_players_add(&in_match, i);
    purr_player_set bound = {0};
    const uint8_t anonymous[32] = {0};
    uint32_t own = 0; // This machine's player, who leaves with it
    for (uint32_t i = 0; i < s->players; i++) {
        if (s->scoped_accounts && s->digests[i] && memcmp(s->identities[i], anonymous, 32)) purr_players_add(&bound, i);
        if (!s->connections[i].used) continue;
        purr_players_add(&in_match, i);
        if (s->connections[i].local) own = i + 1u;
    }
    const bool open = !s->closed && s->desc.transports[1].send;
    purr_write_varint(w, own);
    purr_write_u8(w, open ? 1u : 0u);
    purr_write_bytes(w, s->room_code, PURR_ROOM_CODE_LENGTH);
    const uint32_t key = (uint32_t)strlen(s->room_key);
    purr_write_u8(w, (uint8_t)key);
    purr_write_bytes(w, s->room_key, key);
    write_players(w, &in_match);
    for (uint32_t i = 0; i < s->players; i++) {
        if (purr_players_has(&in_match, i)) purr_write_u64(w, s->digests[i]);
    }
    // A banned player can be in the match still: one of the world it went on
    // from, who hasn't come back to it, and leaves once that's too long
    write_players(w, &s->banned);
    for (uint32_t i = 0; i < s->players; i++) {
        if (!purr_players_has(&s->banned, i)) continue;
        purr_write_u64(w, s->digests[i]);
        uint32_t n = 0;
        while (n < PURR_MESSAGE_BYTES - 1u && s->ban_messages[i][n]) n++;
        purr_write_u8(w, (uint8_t)n);
        purr_write_bytes(w, s->ban_messages[i], n);
    }
    purr_player_set away = {0};
    for (uint32_t i = 0; i < s->players; i++)
        if (s->digests[i] && !purr_players_has(&in_match, i) && !purr_players_has(&s->banned, i) && !purr_players_has(&s->replaced, i)) purr_players_add(&away, i);
    write_players(w, &away);
    for (uint32_t i = 0; i < s->players; i++) if (purr_players_has(&away, i)) purr_write_u64(w, s->digests[i]);
    write_changes(s, w);
    // Keep verified reservations even while away. The active set alone would rejoin absent players.
    if (purr_players_any(&bound)) {
        purr_write_bytes(w, s->account_salt, 32);
        write_players(w, &bound);
        for (uint32_t i = 0; i < s->players; i++) if (purr_players_has(&bound, i)) purr_write_bytes(w, s->identities[i], 32);
    }
    assert(!w->overflow);
}

static void send_handover(purr_server *s)
{
    if (!hands_over(s)) return;
    purr_writer w = {s->handover, handover_capacity(s->players), 0, false, false};
    write_handover(s, &w);
    const uint64_t hash = purr_hash(s->handover, w.size);
    if (hash != s->handover_hash || !s->handover_version) {
        s->handover_hash = hash;
        s->handover_version++;
        s->handover_changed = s->now;
    }
    if (s->now - s->handover_changed > HANDOVER_EVERY && s->now - s->handover_sent < HANDOVER_EVERY) return;
    s->handover_sent = s->now;
    // To each player in parts of its connection's length
    for (uint32_t i = 0; i < s->players; i++) {
        connection *c = &s->connections[i];
        if (!c->used || c->local) continue;
        if (c->reliable && c->handover_gone == s->handover_version && s->now - c->handover_at < HANDOVER_EVERY) continue;
        c->handover_gone = s->handover_version;
        c->handover_at = s->now;
        const uint32_t parts = (w.size + c->part - 1u) / c->part;
        for (uint32_t part = 0; part < parts; part++) {
            purr_writer p = {s->packet, c->limit, 0, false, false};
            authenticated_header(&p, MSG_HANDOVER, s->cookies[i], c->nonce);
            purr_write_u32(&p, s->handover_version);
            purr_write_varint(&p, w.size);
            purr_write_varint(&p, part);
            const uint32_t from = part * c->part;
            purr_write_bytes(&p, s->handover + from, w.size - from < c->part ? w.size - from : c->part);
            send_packet(&s->desc.transports[c->transport], c->address, &p, &s->traffic);
        }
    }
}

// Whether a player of another machine is in the match, whose clock ran on while this machine stopped
static bool others_joined(const purr_server *s)
{
    for (uint32_t i = 0; i < s->players; i++) {
        const connection *c = &s->connections[i];
        if (c->used && c->greeted && !c->local) return true;
    }
    return false;
}

bool purr_server_others(const purr_server *s) { return others_joined(s); }

uint32_t purr_owed_most(const uint32_t tick_rate)
{
    const uint32_t keep = (uint32_t)(OWED_SECONDS * (double)tick_rate);
    return keep < OWED_TICKS_MOST ? keep : OWED_TICKS_MOST;
}

// The ticks a server is still behind after an update ran all it may (MAX_TICKS). Its machine stopped, and what it drops
// leaves the clock of everyone who joined as much too far ahead: their inputs wait that much longer, and they play at
// half speed until it's given back (clock_back). So up to OWED_SECONDS of them stay due, which the updates after run,
// and each SERVER says how many are left. One nobody else plays in drops them all, as does one that hasn't got there in
// OWED_WHILE: its machine is too slow for the match, and would run every update at its longest for ever.
uint32_t purr_owed_keep(purr_owed_ticks *owed, const uint32_t behind, const bool others, const uint32_t tick_rate, const double now)
{
    if (!behind) {
        owed->behind_since = -1.0;
        owed->swamped = false;
        return 0;
    }
    if (owed->behind_since < 0.0) owed->behind_since = now;
    if (now - owed->behind_since > OWED_WHILE) owed->swamped = true;
    if (owed->swamped || !others) return 0;
    const uint32_t most = purr_owed_most(tick_rate);
    return behind < most ? behind : most;
}

static void keep_owed(purr_server *s, const uint32_t behind)
{
    const uint32_t keep = purr_owed_keep(&s->owed, behind, others_joined(s), s->desc.tick_rate, s->now);
    if (behind > keep) { // The time past that is dropped: the clock is where it says so many are due
        s->clock_base = s->tick + keep;
        s->clock_start = s->now;
    }
    s->owes += keep;
}

void purr_server_set_clock(purr_server *s, const purr_world_clock *clock)
{
    s->clock = *clock;
    s->clocked = true;
}

// How many ticks it should have run by now, on its own clock or its world's
static uint64_t ticks_due(const purr_server *s)
{
    if (!s->clocked) return (uint64_t)s->clock_base + ticks_in(s->now - s->clock_start, s->desc.tick_rate);
    const int64_t due = s->clock.due + (int64_t)ticks_in(s->now - s->clock.since, s->desc.tick_rate);
    return due > 0 ? (uint64_t)due : 0u;
}

// Why the game's match can't go on, or NULL: code of its never came to an end and was left (purr/endless.h)
static const char *never_ends(const purr_game *game, const bool forget)
{
    return game->endless ? game->endless(forget) : NULL;
}

void purr_server_update(purr_server *s, const double now)
{
    land(s);
    const double still = purr_stood_still(s->now, now);
    s->now = now;
    s->updates++;
    s->whole_work = 0;
    if (still > 0.0) {
        for (uint32_t i = 0; i < s->players; i++) s->connections[i].last_heard += still;
    }
    s->owes = s->host_owes;
    for (uint32_t i = 0; i < 2; i++) server_receive(s, i);
    for (uint32_t i = 0; i < s->players; i++) {
        connection *c = &s->connections[i];
        if (c->used) c->reliable = c->far_reliable && purr_transport_reliable(&s->desc.transports[c->transport], c->address);
        if (!c->used || (c->greeted && s->desc.transports[c->transport].says_lost)) continue;
        if (now - c->last_heard > (c->greeted ? timeout_of(s->game, s->desc.timeout) : HELLO_TIMEOUT)) drop_connection(s, c);
    }
    prepare_wanted(s); // What waited from the updates before, then what this one's packets asked for
    // Players of the world it went on from who didn't come back in time left
    if (now >= s->present_until && purr_players_any(&s->present)) {
        for (uint32_t i = 0; i < s->players; i++) {
            if (!purr_players_has(&s->present, i)) continue;
            add_event(s, EVENT_LEAVE, i);
            s->away_since[i] = now > 0.0 ? now : 1e-9;
        }
        s->present = (purr_player_set){0};
    }
    if (now >= s->present_until && purr_players_any(&s->joining)) { // ...and one whose join it never had was never in it
        for (uint32_t i = 0; i < s->players; i++) {
            if (purr_players_has(&s->joining, i) && !s->connections[i].used) s->away_since[i] = now > 0.0 ? now : 1e-9;
        }
        s->joining = (purr_player_set){0};
    }
    if (s->ended) discard_preparation(s);
    if (!s->ended && !s->preparation_journals && s->game->tick_client_events && s->game->prepare_pending
        && s->game->prepare_pending(s->world)) s->preparation_journals = purr_alloc_zeroed(s->players, sizeof *s->preparation_journals);
    const bool prepared = s->ended || purr_preparation_update_server(&s->preparation, s->game, s->world,
                                                          s->desc.jobs, s->preparation_journals, &s->preparation_events,
                                                          &s->storage);
    // Preparing a scene can run its spawn handlers before the next tick.
    if (s->game->prepare_pending && s->game->uses_finish && !s->ended && !s->preparation)
        s->ended = s->game->ended(s->world);
    if (!prepared) { s->clock_base = s->tick; s->clock_start = now; }
    // The last tick that's due runs beside the session's frame where it can: it's begun once everything below
    // has gone out, as nothing reads the server while it runs
    bool fly = false;
    if (prepared && (s->started || s->clocked) && !s->ended) {
        const uint64_t due = ticks_due(s), most = s->clocked && s->clock.through < due ? s->clock.through : due;
        for (uint32_t n = 0; s->tick < most && n < MAX_TICKS && !s->ended; n++) {
            if ((uint64_t)s->tick + 1u == due && can_fly(s)) {
                fly = true;
                break;
            }
            server_tick(s);
            if (s->game->prepare_pending && s->game->prepare_pending(s->world)) break;
        }
        if (never_ends(s->game, false)) s->ended = true;
        const uint64_t at = (uint64_t)s->tick + (fly ? 1u : 0u);
        const uint32_t behind = at < due && !s->ended ? (uint32_t)(due - at < UINT32_MAX ? due - at : UINT32_MAX) : 0u;
        if (s->clocked) s->owes += behind < s->clock.most ? behind : s->clock.most; // What it drops is for the whole world
        else keep_owed(s, behind);
    }
    if (s->clocked && s->clock.more && !s->ended) return; // The update that follows sends it
    s->repair_work = 0;
    // The repairs this update starts: read in the connections' order, packed together, and sent below, each where its
    // player's turn is
    // (A streamed repair waits for its stream's gap since the last; it's asked for again meanwhile, and the next is
    // the latest endpoint. A big repair read in the last update is sent, and those still to start wait for the next
    // update once this one has read REPAIR_UPDATE_MOST.)
    // The players whose repair is due, in the connections' order: each is started, until the update has read
    // REPAIR_UPDATE_MOST. With threads they're read at once (repairs_read) and then started in that order, as many
    // as reading them one after another would have, the rest read for nothing: the same repairs, read the same.
    uint32_t due = 0;
    const bool waits = ending(s), over = s->ended && !waits;
    s->over = over;
    for (uint32_t i = 0; !over && i < s->players; i++) {
        connection *c = &s->connections[i];
        // (One against its own run is of that run alone: a player that confirmed more since, or said it of other ticks,
        // asked again or needs none)
        if (c->repair_pending_own && c->repair_pending
            && (c->said_run->from != c->frame_ack || c->said_run->to != c->repair_pending)) c->repair_pending = 0;
        // (...and one of a run that goes past the match's last tick, where the server was likely to be by now, would wait
        // for a tick that never comes: it's put right as of the last one, whole, which its run says nothing about)
        if (waits && c->repair_pending_own && c->repair_pending > s->tick) {
            c->repair_pending = s->tick;
            c->repair_pending_own = false;
            c->repair_pending_stream = false;
        }
        if (!c->used || c->welcoming || c->making || c->whole_wanted || !c->repair_pending
            || (c->repair_pending_own && c->repair_pending > s->tick)
            || (c->repair_pending_stream && c->repair_gap > 1u && s->tick - c->repair_streamed < c->repair_gap)) continue;
        if (!s->repair_starts) s->repair_starts = purr_alloc_zeroed(s->players, sizeof *s->repair_starts);
        s->repair_starts[due++] = (repair_start){.c = c, .tick = c->repair_pending_stream ? s->tick : c->repair_pending,
                                                 .own = c->repair_pending_own ? c->said_run : NULL};
    }
    const purr_jobs *jobs = s->desc.jobs;
    const bool together = due > 1u && jobs && jobs->run && jobs->threads >= 2u;
    if (together) repairs_read(s, s->repair_starts, due);
    uint32_t started = 0;
    for (uint32_t i = 0; i < due; i++) {
        repair_start *r = &s->repair_starts[i];
        if (s->repair_work >= REPAIR_UPDATE_MOST) { // Waits for the next update
            if (together) repair_drop(r);
            continue;
        }
        connection *c = r->c;
        if (c->repair_pending_stream) c->repair_streamed = r->tick;
        c->repair_pending = 0;
        // (Read already where they were read together: every one before `stop` is; and packed below if it wasn't)
        if (!together || !r->read_done) repair_read(s, c, r->tick, r->own, r);
        repair_take(s, r);
        if (r->kind == REPAIR_NONE) continue;
        if (started != i) s->repair_starts[started] = *r;
        if (!together) repair_post(s, &s->repair_starts[started]);
        started++;
    }
    if (started) repairs_packed(s, s->repair_starts, started);
    // Those that came to a whole projection wait for it, and it's prepared now where the update has allowance left
    for (uint32_t i = 0; i < started; i++) (void)repair_wants_whole(s, &s->repair_starts[i]);
    prepare_wanted(s);
    for (uint32_t i = 0, next = 0; i < s->players; i++) {
        connection *c = &s->connections[i];
        if (!c->used) continue;
        if (over || (waits && !c->local && !lacks_ending(s, c))) { // Every update, until they've all gone
            send_bye(s, c->transport, c->address, s->cookies[i], c->nonce);
        } else if (c->welcoming) { // Until it writes back
            send_welcome(s, c);
        } else {
            if (next < started && s->repair_starts[next].c == c) repair_send(s, &s->repair_starts[next++]);
            else if (c->making && c->making->update != s->updates) finish_client_repair(s, c);
            if (c->whole_wanted == WHOLE_WORLD && !c->sending) {
                // Its world waits for an update with allowance left: nothing yet, which a WELCOME says, and no tick
                // (it couldn't run them)
                send_welcome(s, c);
            } else if (c->sending) {
                if (c->snapshot_kind < SEND_CLIENT_REPAIR) send_welcome(s, c);
                send_chunks(s, c);
                if (c->snapshot_kind == SEND_CLIENT_HASHES) send_frames(s, c);
            } else {
                send_frames(s, c);
                if (s->published_count && !mirrors(s, c)) send_downloads(s, c);
            }
        }
    }
    prepare_wanted(s); // A player the sending found too far behind for the ticks kept
    if (s->published_count) forget_published(s);
    if (!s->ended) send_handover(s);
    if (fly) fly_tick(s, now);
}

const void *purr_server_world(const purr_server *s)
{
    land((purr_server *)(uintptr_t)s); // As it is after the tick that's running, if one is
    return s->world;
}

void purr_server_store_release(purr_server *s)
{
    land(s); // The line is the thread's that ends ticks
    if (!s->tick) purr_storage_take(&s->held, &s->storage); // The start's, which no tick's record has
    if (s->held.count) purr_storage_send(&s->stored, &s->held, s->desc.io, true);
}

bool purr_server_store_settle(purr_server *s)
{
    land(s);
    return purr_storage_settle(&s->stored, s->desc.io);
}

bool purr_server_store_answer(purr_server *s, const uint64_t number, const uint32_t outcome, const uint8_t *data,
                              const uint32_t size, const bool more)
{
    if (!s || !s->stored.host) return false;
    land(s); // The line is the thread's that ends ticks
    return purr_storage_answer(&s->stored, number, outcome, data, size, more);
}

uint32_t purr_server_tick(const purr_server *s)
{
    return s->tick;
}

uint32_t purr_server_refused_builds(const purr_server *s) { return s->refused_builds; }

bool purr_server_over(const purr_server *s) { return s && s->over; }

bool purr_server_ended(const purr_server *s) { return s->ended; }

uint32_t purr_server_player_count(const purr_server *s)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < s->players; i++) n += s->connections[i].used ? 1u : 0u;
    return n;
}

void purr_server_recovery_state(const purr_server *s, purr_server_recovery *out)
{
    uint64_t *digests = out->digests;
    uint8_t (*identities)[32] = out->identities;
    char (*ban_messages)[PURR_MESSAGE_BYTES] = out->ban_messages;
    *out = (purr_server_recovery){.digests = digests, .identities = identities, .ban_messages = ban_messages};
    out->banned = s->banned;
    out->replaced = s->replaced;
    for (uint32_t i = 0; ban_messages && i < s->players; i++) memcpy(ban_messages[i], s->ban_messages[i], PURR_MESSAGE_BYTES);
    out->players = s->present;
    out->closed = s->closed;
    out->tick_rate = s->desc.tick_rate;
    out->seed = s->seed;
    out->started = s->started;
    out->dt = s->dt;
    for (uint32_t i = 0; i < s->players; i++) {
        if (s->connections[i].used && s->connections[i].greeted) purr_players_add(&out->players, i);
        out->digests[i] = s->digests[i];
        memcpy(out->identities[i], s->identities[i], 32);
    }
    for (uint32_t i = s->event_count; i-- > 0;) {
        const uint32_t player = s->events[i][1];
        if (s->events[i][0] == EVENT_NUMBER) continue;
        if (s->events[i][0] == EVENT_JOIN) purr_players_remove(&out->players, player);
        else {
            purr_players_add(&out->players, player);
            purr_players_add(&out->leaving, player);
        }
    }
}

bool purr_server_player_identity(const purr_server *s, const purr_player_id player, uint8_t identity[32])
{
    if (!identity) return false;
    memset(identity, 0, 32);
    if (!s || !s->desc.identity || !player.id || player.id > s->players || !s->digests[player.id - 1u]) return false;
    memcpy(identity, s->identities[player.id - 1u], 32);
    const uint8_t zero[32] = {0};
    return memcmp(identity, zero, 32) != 0;
}

// Sends the player on `c` away, kicked or banned, and tells them so for a while
static void send_away(purr_server *s, connection *c, const char *message, const bool banned)
{
    const uint32_t index = (uint32_t)(c - s->connections);
    kicked *k = &s->kicks[index];
    *k = (kicked){.used = true, .cookie = s->cookies[index], .transport = c->transport, .address = c->address,
                  .nonce = c->nonce, .banned = banned};
    copy_message(k->message, message, PURR_MESSAGE_BYTES - 1u);
    send_kicked(s, k);
    drop_connection(s, c);
}

bool purr_server_kick(purr_server *s, const purr_player_id player, const char *message)
{
    const int32_t index = purr_player_index(player);
    if (index < 0 || (uint32_t)index >= s->players) return false;
    connection *c = &s->connections[index];
    if (!c->used || c->local) return false;
    send_away(s, c, message, purr_players_has(&s->banned, (uint32_t)index));
    return true;
}

bool purr_server_ban(purr_server *s, const purr_player_id player, const char *message)
{
    const int32_t index = purr_player_index(player);
    if (index < 0 || (uint32_t)index >= s->players || !s->digests[index]) return false; // Nobody played there
    connection *c = &s->connections[index];
    // This machine's own player, and one still joining for the first time, whom no PlayerID names yet
    if (c->used && (c->local || (c->new_player && !c->greeted))) return false;
    purr_players_add(&s->banned, (uint32_t)index);
    copy_message(s->ban_messages[index], message, PURR_MESSAGE_BYTES - 1u);
    if (c->used) send_away(s, c, message, true);
    return true;
}

bool purr_server_unban(purr_server *s, const purr_player_id player)
{
    const int32_t index = purr_player_index(player);
    if (index < 0 || (uint32_t)index >= s->players || !purr_players_has(&s->banned, (uint32_t)index)) return false;
    purr_players_remove(&s->banned, (uint32_t)index);
    memset(s->ban_messages[index], 0, PURR_MESSAGE_BYTES);
    s->kicks[index].used = false; // Let straight in again, whether it heard of the ban or not
    if (s->away_since[index] == 0.0 && !s->connections[index].used) s->away_since[index] = s->now > 0.0 ? s->now : 1e-9;
    return true;
}

bool purr_server_banned(const purr_server *s, const purr_player_id player)
{
    const int32_t index = purr_player_index(player);
    return s && index >= 0 && (uint32_t)index < s->players && purr_players_has(&s->banned, (uint32_t)index);
}

bool purr_server_lost(purr_server *s, const uint32_t transport, const purr_address address)
{
    connection *c = transport < 2u ? find_connection(s, transport, address) : NULL;
    if (!c || c->local) return false;
    drop_connection(s, c); // As its silence would have, its timeout later
    return true;
}

// ---------------------------------------------------------------------------
// Client

// Host migration: what the server last said a player needs to take the match
// over when it goes, or to join the one who did (see send_handover).
typedef struct handover {
    uint32_t version; // 0: none yet
    uint32_t own;     // The server's own player plus one, 0 for none
    bool open;
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    purr_player_set in_match;
    uint64_t *digests; // Active players, bans and verified reservations
    uint8_t account_salt[32];
    uint8_t (*identities)[32];
    purr_player_set banned; // ...whose messages these are (owned), NULL when nobody is
    char (*ban_messages)[PURR_MESSAGE_BYTES];
    change *changes; // The joins and leaves an earlier world may not have (write_changes)
    uint32_t change_count;
} handover;

static void free_handover(handover *h)
{
    free(h->identities);
    h->identities = NULL;
    free(h->digests);
    free(h->ban_messages);
    free(h->changes);
    h->digests = NULL;
    h->ban_messages = NULL;
    h->changes = NULL;
    h->change_count = 0;
}

// Who's in a match that goes on from its world of `tick` (the ticks before it ran), of those the record says are:
// `players` are in that world, `joining` joined after it, and join again as they come back, and `leaving` left after it
// (one who came back since is both). Numbers that went to somebody else after it are `replaced`.
typedef struct resumed {
    purr_player_set players, joining, leaving, replaced;
} resumed;

static resumed resumed_at(const handover *h, const uint32_t tick)
{
    resumed at = {.players = h->in_match};
    purr_player_set changed = {0};
    for (uint32_t i = 0; i < h->change_count; i++) {
        const change *c = &h->changes[i];
        if (c->tick < tick) continue; // That world has it
        if (c->kind == EVENT_JOIN_REPLACING) purr_players_add(&at.replaced, c->player);
        if (purr_players_has(&changed, c->player)) continue; // The first says whether they were in it
        purr_players_add(&changed, c->player);
        purr_players_remove(&at.players, c->player);
        if (c->kind == EVENT_LEAVE) purr_players_add(&at.leaving, c->player);
        if (purr_players_has(&h->in_match, c->player)) purr_players_add(&at.joining, c->player);
    }
    return at;
}

// A room's most. A relay says how long an input its room takes; one that says nothing takes CONSENSUS_PLAIN_INLINE.
enum { CONSENSUS_TICKS = 600, CONSENSUS_PLAYERS = 64, CONSENSUS_INLINE = 255, CONSENSUS_PLAIN_INLINE = 64 };

// A tick's frame as it comes, in pieces. The pieces it has are a bit each,
// after its bytes: a frame can take as many pieces as the game's inputs make.
typedef struct pending_frame {
#if defined(PURR_TEST_CONSENSUS)
    // Only the in-process fixture can attach an output to a locally assembled frame.
    // Received frames always require a matching server hash.
    uint64_t *report;
#endif
    uint32_t tick;
    uint32_t size;
    uint32_t pieces;
    uint32_t had;   // Pieces it has so far
    uint8_t *data;  // `size` bytes, then a byte per piece: 1 once it came
    uint8_t *brief; // Until it came whole: it without the inputs that came early (early_fill), `brief_size` bytes
    uint32_t brief_size;
    // The downloads its commands name (big ones, see DOWNLOAD), read once
    // its pieces are all there: it's complete once it has those too
    uint32_t names[PURR_COMMANDS_PER_TICK + SHARD_DOWNLOADS_PER_TICK];
    uint8_t name_count;
    bool read;
    // Local consensus only, a bit a seat: who's in the match after this frame's changes and who of them came back. Where
    // somebody else has a seat than before it, who was there before it and still is: 0 in any other
    uint64_t roster, rejoined, stayed;
    bool out; // ...and this machine's own player isn't in the match (purr_client.out)
    purr_entity *destroyed;
    uint32_t destroyed_count;
    purr_event_log events;
    bool events_apart;    // ...and the server ran something in it that no client does (FRAME_LOCAL_EVENTS)
    bool events_digested; // It has the journal's hash in place of it
    uint32_t events_digest;
    bool invalid;
    bool has_report; // A historical consensus tick may have a comparison hash.
    const uint8_t *edits; // In Consensus, what developers changed in it (consensus_edits.h): in `data`, once it's kept
    uint32_t edits_size;
} pending_frame;

static void drop_frame(pending_frame *f)
{
    free(f->data);
    free(f->brief);
    free(f->destroyed);
    purr_event_log_free(&f->events);
    *f = (pending_frame){0};
}

// A big command on its way down from the server, or whole, kept until the
// tick that names it is run (DOWNLOADS_MOST of them at most)
typedef struct download {
    uint32_t number;
    uint32_t size;
    uint32_t chunks;
    uint32_t had;
    uint8_t *data;
    uint8_t *have;
} download;

static void free_download(download *d)
{
    free(d->data);
    free(d->have);
    *d = (download){0};
}

static bool download_whole(const download *d)
{
    return d->number && d->had == d->chunks;
}

// How many of the server's ticks a client runs at one moment (in a frame),
// so that catching up with seconds of a match is spread over its frames
// (catch_up_room).
typedef struct catch_up {
    uint32_t most;   // Ticks, at the most
    uint32_t least;  // ...and with a clock, this many whatever they cost...
    uint64_t time;   // ...then no more than this many nanoseconds' worth
} catch_up;

typedef struct early_chunk {
    uint32_t index;
    uint16_t size;
    uint8_t bytes[CHUNK];
} early_chunk;

struct purr_client {
    // What its messages call the server: the address joined, as the player gave it or as purr_address_format says
    // it ("" where neither names it to a person: a network's numbers)
    char server_name[PURR_SERVER_NAME_BYTES];
    purr_preparation *preparation;
    // What the preparation sent of the scenes the world before `prepared_tick` asked for: that tick's events, each time it
    // runs until it's confirmed
    purr_event_log preparation_events;
    uint32_t prepared_tick;
    purr_entity *prepared_reported;
    uint32_t prepared_count, prepared_room;
    purr_client_desc desc;
    struct consensus_client *consensus; // Only the local transport can opt in, never a packet.
    // Its player isn't in the match, as of the last tick run and of the last one heard: the relay heard nothing of them for
    // the game's timeout. The ticks come all the same, and the first thing this machine says puts them back in.
    bool out, out_ahead;
    packet_port *packets; // Its session's: NULL for a client with none
    struct early_inputs *early; // The others' inputs before their ticks run: NULL in a match without them (session_early.h)
    purr_client *const *peers; // Other shards on this machine, borrowed during the update
    uint32_t peer_count;
    struct arrivals *arrivals; // What other shards' clients predict comes here: NULL where none does (session_arriving.h)
    // Its session's, for a recorder (purr_session_record): each tick it confirms from the server's frame, as a
    // journal record of it (journal_tick's: the frame and the downloads it names), with the worlds before and after
    void (*journal)(void *user, uint32_t tick, const uint8_t *record, uint32_t size, const void *before, const void *after);
    void *journal_user;
    uint32_t history_cut; // As of the latest world sent, including a late join after a cut
    bool journal_restart;
    uint32_t packets_said; // The types this machine hears, as it last said them (packet_port.serial), and when
    double packets_said_at;
    bool relay_packets;    // Its room's relay passes packets on (session_consensus.h)
    bool sharing; // Its session's (purr_session_share), and the tools' messages with the server
    share_stream share;
    // ...or in a match with no host, with each player's tool, passed on by the room (session_consensus.h)
    share_stream *seats;   // CONSENSUS_PLAYERS of them, NULL until a room says who has a tool
    uint64_t tools;        // Whose machine has one, a bit a seat: this one's too
    double seats_may, seats_at; // Datagrams it may send now, and as of when
    uint32_t seats_next;   // Whose turn it is
    const purr_game *game;
    purr_session_state state;
    purr_disconnect_reason reason;
    char message[PURR_MESSAGE_BYTES]; // A kick's
    uint32_t nonce;
    double created;
    double last_hello;
    double last_heard;
    double patience; // How long a room's host has to answer its HELLO, where that's more than ROOM_TIMEOUT
    double now;
    // Its session's server runs ticks beside the frame: views are of `view_now`, the frame before's update
    bool view_behind;
    double view_now;
    bool welcomed;
    // The longest datagram it sends and is sent: what its network carries until the server's WELCOME says the
    // lesser of that and its own, and the bytes of a part of what goes in several (limit - PART_ROOM)
    uint32_t limit, part;
    bool asset_failed; // Retry self-contained state after an unavailable asset reference.
    int32_t player;
    bool server_input_mine; // On the server's machine: its input is the server's too
    uint32_t tick_rate;
    uint32_t server_tick; // The server's, as it last said while sending a world
    // ...and as it last said at all: the ticks before it are the ones it has
    // run. The update it said so in, of this machine's, and what the answer
    // that said it took to be read, if it echoed a time (as rtt_ms)
    uint32_t heard_tick;
    uint64_t heard_update;
    uint32_t heard_trip_ms;
    bool heard_timed;
    uint64_t updates; // Updates it has had
    uint16_t their_time;
    bool far_reliable; // The server's own connection brings everything, its last SERVER said (HEADER_RELIABLE_BIT)...
    bool reliable;     // ...and so does this machine's (purr_transport.reliable): what it sends goes once
    uint32_t rtt_ms;  // What an answer takes to be read: from the update that sent to the update that reads it
    uint32_t ping_ms; // ...and the network's part of that alone (measure)
    double arrived;   // When the datagram being read arrived, by the transport's clock (arrived_of)
    // The times it last sent, as it said them, and when by the transport's clock
    struct {
        uint16_t said;
        double at;
    } sent[SENT_TIMES];
    uint32_t sent_count;
    uint32_t input_ack; // The server has every input before this tick
    command_queue commands;
    bool commands_rebase; // Pending intent carried to another server's authoritative snapshot
    bool commands_need_world; // A changed layout needs the remote server's current sequence first
    // A big command on its way up, one at a time: the upload's number (its
    // count of them, from 1), which pending command (by channel and
    // sequence), its chunks as the server last said it has them, and when
    // each was sent
    uint32_t upload_number;
    uint32_t upload_count; // Uploads so far: the next's number
    uint32_t upload_channel;
    uint32_t upload_sequence;
    uint32_t upload_ack;
    uint64_t upload_mask;
    double *upload_sent;
    uint32_t upload_chunks;
    // Big commands on their way down, or whole, for the ticks that name them
    // (see `download`), and the last it had whole, which it says until the
    // next comes
    download downloads[DOWNLOADS_MOST];
    uint32_t download_done;
    uint32_t download_acked;
    uint32_t download_sent_whole;
    uint16_t download_sent_said;
    uint32_t download_seen_whole;
    uint16_t download_seen_said;

    // What's being received: the world, or the hashes of its pages
    bool receiving;
    uint32_t snapshot_tick;
    uint32_t snapshot_number;
    uint8_t snapshot_kind;
    uint32_t snapshot_size;
    uint32_t chunk_count;
    uint32_t chunks_had;
    // Spare chunks of what's being received (on_spare): those that came, a whole chunk's bytes each, SPARE_MOST to
    // a block of SPARE_BLOCK chunks (`spare_room` in all), and each block's stride as its first spare said it
    uint8_t **spares, *spare_strides;
    uint32_t spare_room;
    uint8_t *snapshot;        // In one piece: from the start up to RECEIVE_AT_ONCE bytes, else once it's whole...
    uint8_t **snapshot_parts; // ...and until then RECEIVE_BLOCK chunks to each of these, NULL before any of them came
    uint8_t *chunk_have;
    uint32_t got_number; // The last thing it had whole
    uint32_t got_acked;
    uint32_t got_sent_number;
    uint16_t got_sent_said;
    uint32_t got_seen_number;
    uint16_t got_seen_said;
    // Last SERVER packet echoed by `their_time`, when SERVER_ECHO_OK was set
    uint32_t echo_tick;
    uint32_t echo_input_ack;
    double echo_at;
    bool echo_valid;
    bool echo_has_input_base;
    // Unordered traffic can deliver a chunk before its WELCOME. Retain at
    // most one send burst, authenticated but not adopted until its metadata.
    early_chunk *early_chunks;
    uint32_t early_number, early_count;
    // It asks for the world again (true), and why where that is because it found its own otherwise than the
    // server's (WORLD_DIFFERS, which a client that has the whole world says: play): the world that comes while it
    // asks so is a resync, and every other world sent again a world resend (purr_client_status). The reason is the
    // asking's: it stands until a world is loaded, through a transfer that failed on the way.
    uint8_t need_snapshot;
    uint32_t repair_tick; // Exact projected endpoint pending authoritative correction; 0 otherwise.
    bool repair_stream;
    own_run own;          // What it asks for that repair against
    uint32_t own_refused; // The repair_tick whose repair made against it didn't come out: it's asked for whole
    double repaired_at;   // When the last one landed, where any did (`repairs`)
    bool snapshot_stream;
    bool snapshot_edit; // It has a debugger's edit in it (WELCOME_EDIT)
    bool snapshot_events; // ...or events in front of it (WELCOME_EVENTS)
    uint32_t events_missed; // purr_client_missed_events
    float join_progress; // purr_client_status.join_progress
    uint32_t resyncs;
    // purr_client_keep_differences: its own world of the tick that came out otherwise (differed_tick), run on to
    // differed_mine_tick, and the server's world it's compared with once that comes
    bool keep_differences;
    void *differed_mine, *differed_theirs;
    uint32_t differed_tick, differed_mine_tick, differed_compared;
    bool differed_waiting, differed_ready, differed_ran;
    uint32_t world_resends;
    uint32_t repairs;
    uint32_t near_skips; // purr_client_status.near_kept
    uint64_t world_bytes;
    uint8_t *repair_candidate;
    uint32_t repair_candidate_size, repair_candidate_target;
    void *repair_candidate_world;
    uint32_t repair_candidate_tick;
    bool repair_candidate_waiting;
    double repair_candidate_started;
    traffic traffic;
    uint64_t cookie;

    // The world it builds the one being received from: the one it was given
    // (purr_client_desc.base) until it has its own, then a snapshot of its
    // own. Once the hashes of the world at answered_tick came, `lacks` says
    // which of their pages it lacks.
    void *base;
    uint32_t base_ticks; // Of a match it started itself, the ticks to run before the server's world is compared (run_base)
    bool base_failed; // A world built from one came out wrong: the next comes whole
    bool answered;
    uint32_t answered_tick;
    uint32_t answered_number;
    uint32_t lacks_size;
    uint8_t lacks[LACKS_BYTES];
    // The world it was given (purr_client_desc.base) as it was, until its
    // first world comes, where its host listens: one this machine had, so what
    // the match's world has beyond it is all that's new here (hear_arrived).
    void *had;

    // Snapshots: the world at each tick from `verified`, the last the server
    // confirmed, to `ahead`, the last it predicted, at worlds[tick % ring], and
    // the one before them, which views blend from
    bool loaded;
    // Its ticks' journals come whole (CLIENT_JOURNALS), as the last `journals_alike` of them were what its own runs
    // made, short of the `journals_needed` in a row after which their hashes will do (journal_known)
    bool journals_whole;
    uint32_t journals_alike, journals_needed;
    uint32_t first_tick; // The tick of the world that arrived last: nothing before it
    void **worlds;
    uint32_t ring;
    uint32_t kept_from; // Worlds of ticks before it may be gone from the ring, wherever `ahead` is now
    uint32_t verified;
    uint32_t ahead;
    // Who joined and left, by the ticks as they're confirmed (purr_session_next_player): the last of them, how many there
    // were, and which client of this program's it is
    struct { uint32_t tick, player; bool joined; } came[PURR_SESSION_CAME];
    uint32_t came_count;
    uint64_t made;
    double verified_view; // Confirmed presentation time, held when no newer confirmed state exists.
    // Where it would be had every tick come in time (settle_verified_view); and what stood ready and wasn't needed,
    // to be made up (advance_verified_view): the least of any frame of this stretch, how many seconds the stretch is
    // by now, and the ticks still to make up
    double verified_due, verified_spare, verified_spare_for, verified_spend;
    purr_view_time presented_view;
    windows w;              // From the match's tick rate, once welcomed
    pending_frame *frames;

    // Its own inputs, packed, by tick. It samples them for `sampled` on, as
    // its clock says, however far it runs: `delay` ticks short of them
    // (purr_prediction), so an input is sampled that many ticks before the
    // tick it's for is run.
    uint32_t *input_tick;
    uint16_t *input_size;
    uint8_t *inputs;
    uint32_t sampled;       // The next tick to sample an input for: at least `ahead`
    // Its last CLIENT packet: when, how long (its bytes are after `packet`'s),
    // and whether the server said anything since, which it answers at once
    double client_sent;
    uint32_t client_sent_size;
    uint32_t client_sent_read_at;
    uint32_t client_sent_verified;
    uint32_t client_sent_first;
    uint32_t client_sent_inputs_at; // Where its inputs began, and its flags but for theirs
    uint8_t client_sent_flags;
    bool heard_since_sent;
    double input_spare_until;
    uint32_t inputs_gone; // The ticks before this one had their inputs sent
    uint8_t servers_read; // SERVERs it has read, a count that wraps: each CLIENT says it
    // The first of the inputs it sampled in a row up to `sampled`: it sampled
    // none for the ticks before, which the server runs without one (skip_inputs)
    uint32_t sampled_from;
    // Behind what the server ran by more than an update's worth: its world
    // just came, as old as it took to come, or this machine stopped for a
    // while. It runs what the server sent, so many ticks an update, and
    // predicts nothing until it's level (fall_behind, play)
    bool catching_up;
    // When it last played, and how long after the time before that: an
    // update's length is the shorter of its last two. What it may run of the
    // server's ticks at that moment (catch_up_room), how many it has, in every
    // update at that moment, and when it ran the first of them, with a clock
    double played;
    double took_before;
    double took_prior; // ...and the one before that
    catch_up room;
    uint32_t ran_now;
    uint64_t began_now;
    uint32_t far;       // Updates in a row the server's word had its clock past what it can sample (clock_back)
    uint32_t excess_updates; // Timed replies in a row proving a smaller excess (clock_back)
    uint32_t heard_owes; // How many ticks behind the time the server said it was then, and will still run (clock_back)
    double jumped_at;    // ...and when the confirmed clock last skipped a backlog (play_through)
    uint32_t delay;         // Ticks short of `sampled` it runs
    uint32_t delay_cap;     // The most delay it takes, so its inputs fit their ring
    bool predicts;          // It runs ticks the server hasn't confirmed (Rollback or Owned)
    // The server on the same machine, of the same session, whose player this
    // is: its worlds are the server's, shared after each of its ticks
    // (mirror_tick). It never runs a tick, predicts or checks one, and sees
    // the whole match, as the server does.
    const purr_server *mirror;
    // ...and nobody plays on that machine (purr_session_play): it's no connection of the server's, so it takes no
    // player's place, and sends nothing. It shows the server's world, tick for tick (watch_server)
    bool watches;
    // What that server's start sent (purr_game.start_events), which its local handlers hear of at its first world
    // (hear_start), and let go then
    purr_event_log start_heard;
    // The last projection received or taken locally, never ticked, and the bytes it
    // was loaded from: the next is loaded over it (reload_client_state),
    // keeping what's alike. NULL where the game can't, or none was taken.
    void *taken_world;
    uint8_t *taken_bytes;
    uint32_t taken_size;
    double ticks_took, ticks_mean; // Seconds its ticks took in this moment's updates, and a moment's on the whole (inputs_first)
    bool sampled_first; // Whether this update sampled its inputs before it ran ticks
    uint32_t sampled_last; // ...and up to where it had as the update began
    bool begun;         // The update for `now` got to where its ticks run already (purr_session_update_first)
    double tick_cost;      // Seconds one of its predicted ticks takes, a moving mean (purr_client_desc.now_ns)
    // What running ticks again costs, measured as it happens (note_tick_cost):
    // the first tick of a rollback, which has to find or make what C keeps
    // of the world again, as the last REPLAY_SAMPLES rollbacks had it (their
    // median is what one costs), while the ticks after it cost what a
    // predicted tick does; when the last rollback was; what this update's
    // rollbacks took; and what they take an update on the whole, a moving
    // mean over LOAD_SECONDS (adjust_delay). `rerunning` while predict_from
    // runs ticks again, and which of them it's at.
    double rerun_firsts[REPLAY_SAMPLES];
    uint32_t rerun_count;
    double rerun_at;
    double rolled_back_at;  // ...as rollback_due counts from: not by ticks run beside the ones in use
    double resim_now;
    double rolled_at;       // The moment (`now`) of the last rollback a host's profile counted
    double resim_load;
    bool rerunning;
    uint32_t rerun_tick;
    double delay_at;        // When the delay was last looked at, for that mean
    double lead_mean;       // How far ahead of what's confirmed it's been of late, while level with the server
    double ahead_mean;      // The ticks it was ahead of what's confirmed of late, for what views ease out (purr_client_ease_seconds)
    double ahead_at;        // ...as of when; 0 before the first
    double rollback_now;    // What a rollback would cost now, as last reckoned, and the most one may take: for the status
    double most_now;
    uint32_t again;         // Predicted ticks it ran again so far
    uint32_t ran;           // Ticks it ran so far, all of them...
    uint32_t ran_ahead;     // ...and the predicted ones among them, the first time and again
    uint32_t miss_streak;   // Consecutive confirmed ticks that differed from predicted
    bool stale_pending;     // Confirmed ticks diverged and rollback is deferred by adaptive pacing
    uint32_t stale_ticks;   // Confirmed ticks accumulated since the last rollback
    void *replay_work;      // Owned scratch world stepped in place across intermediate rollback ticks
    uint32_t skipped_from;  // Ring ticks [skipped_from, skipped_to) stepped in place without keeping snapshots
    uint32_t skipped_to;
    // Other players' inputs are guesses past `verified`: their last ones for
    // `guess` ticks, and from there on as if they'd let go
    // (purr_game.let_go_inputs). `let_go` is the first tick it ran that way,
    // when that changed an input: the ticks from it on are other worlds than
    // the same ticks with the last inputs kept. UINT32_MAX: none is.
    uint32_t guess;
    uint32_t let_go;
    uint32_t input_guessed; // First tick whose input a custom guess changed
    // Predicting near its player alone (purr_game.predict_far): the first tick
    // it ran with entities left out as far, whose world is never the server's.
    // UINT32_MAX: none is.
    uint32_t far_from;
    uint32_t far_carry; // Tick whose Owned tags carried over unchanged from the previous predicted tick; UINT32_MAX: re-tag
    // ...and the confirmed tick whose far entities those ticks have: a
    // confirmed tick that leaves what's near as predicted keeps the predicted
    // ticks after it (purr_game.near_same), with far entities that much older,
    // up to FAR_STALE_SECONDS. A world to keep the predicted one in while the
    // confirmed tick runs over it.
    uint32_t far_since;
    void *near_kept;
    struct anew *anew; // Those ticks run again a few an update, before they take the place of the ones here (session_anew.h)
    // ...and the players who own something those ticks run. Another's input is nothing to them: what comes of it, or of a
    // guess at it, runs none of them again (early_take, plays_near).
    purr_player_set near_players;
    // The confirmed world with what's far tagged, to draw while no tick is predicted (drawn_world): the tick it's of, and
    // the update it was made in. 0: none
    void *far_drawn;
    uint32_t far_drawn_tick;
    uint64_t far_drawn_update;
    double slack_since;    // Since when it's had room to spare, to take delay back after a while
    double delay_hold_until; // No change of delay until then: the last one takes a round trip to show

    // The last pair actually drawn. Recording it is free; replay keeps old
    // endpoints only when it is about to replace one of them.
    bool presented;
    bool beside; // A shard's beside its machine's home (purr_client_set_beside)
    bool presented_previous;
    uint32_t presented_tick;
    float presented_alpha;
    void *correction_before;
    void *correction_previous;
    void *correction_after;
    void *correction_after_previous;
    void *correction_spare[2];
    uint32_t correction_spare_count;
    bool correction_after_live;
    bool correction_after_prev_live;
    bool correction_pending;
    bool correction_reset;
    void *born; // What ticks run again made, for the correction they end in (note_born)

    // Its clock: the tick it should have reached is clock_base plus the ticks since clock_start
    double clock_start;
    int64_t clock_base;
    int32_t waited; // How long its inputs waited at the server before their ticks ran, in WAITS, as the server last said
    bool waited_known;
    uint32_t waited_tick; // ...and the server's tick as it said so: the ticks before it are the ones it's about
    // What the server says only counts once it's about inputs sent by the
    // clock as it is now: from the first tick sampled when its time came,
    // after a change (`early_settling` until that tick is known)
    bool early_settling;
    uint32_t early_tick;
    // ...and how long each tick's input waited (keep_early), the newest EARLY_WAITS: less how far ahead its clock had
    // gone by then (`early_ahead`, in WAITS), so those from before a change of the clock still say what they'd be now
    float early_waits[EARLY_WAITS];
    // ...and the same had each been sampled as its tick came, not in the frame after: what the network alone takes, by
    // which an input sampled late is known to be too late (hold_input). How late each tick's was, by its tick
    float early_reaches[EARLY_WAITS];
    float early_lags[EARLY_WAITS];
    // ...and the tick itself, and by when its input had to be sampled to be in time: 0 for one it sampled none for
    uint32_t early_ticks[EARLY_WAITS];
    double early_by[EARLY_WAITS];
    double early_at[EARLY_WAITS]; // When it sampled each tick's, by its tick
    double early_frames[EARLY_FRAMES]; // When its newest updates were
    uint32_t early_frame_count;
    double early_reach; // All but one in EARLY_LATE_ONE_IN of those, less `early_ahead`: only once it heard some
    uint32_t held_from, held_to; // The ticks it last held its input back from
    uint32_t stood_from, stood_to; // ...and that it last stood still for, a frame far longer than the one before
    uint32_t early_heard_of; // How many it heard since `early_since`, the first
    uint32_t early_heard; // The server's tick as it said the last
    double early_since;
    double early_ahead;
    bool early_fresh; // One came since keep_early last went by them
    uint32_t early_missed; // How many in a row were late, up to the last
    double early_eased; // When its inputs last went later...
    double early_again; // ...when they next may, after some were late...
    double early_wait;  // ...and how long that was from then: longer each time going later is what made them late
    double early_from; // When it joined the match
    double clock_slow; // Seconds its clock still has to lose, a little of each update (update_client)
    bool clock_recover; // Lose a proven large excess at CLOCK_RECOVER, ordinary lead tuning at CLOCK_SLOW
    uint32_t late; // Ticks the server ran without an input this machine sampled for them, which came too late
    uint8_t *owed; // The movement in those since the last it sampled (owe_late), an input: NULL for none
    uint32_t owed_until; // ...of the ticks before this one
    struct owed_presses *presses; // The buttons pressed in those (session_presses.h): NULL while none is late
    uint32_t presses_until; // ...of the ticks before this one, each once
    double hold_until; // No clock changes until then: it's still losing what the last one found

    uint8_t *packet;  // PURR_NET_MTU, then the last CLIENT packet sent
    uint8_t *input;   // input_size
    uint8_t *scratch; // scratch_size: inputs and their deltas

    uint32_t players; // How many the game takes: the server's input is the slot after theirs
    handover handover;
    bool handed_over; // The server left saying the match goes on elsewhere
    // A handover record arriving in parts: the version being put together, its
    // size, and its bytes, then a byte per part: 1 once it came
    uint32_t handover_version;
    uint32_t handover_size;
    uint8_t *handover_bytes;

    // What each tick it ran and hasn't had confirmed told its local handlers,
    // so a tick it runs again tells them nothing twice (purr/events.h)
    purr_hearing hearing;
};

// A packet that came, where this machine hears its type: from another player, as a changed server could say anything
static void take_packet(purr_client *c, const purr_player_id sender, const uint32_t type, const uint8_t *data, const uint32_t size)
{
    const packet_port *port = c->packets;
    if (!port || !port->receive || size > PURR_PACKET_BYTES || sender.id == (uint32_t)(c->player + 1)
        || !packet_heard(port->types, port->type_count, type)) return;
    port->receive(port->user, sender, type, data, size);
}

// The types of packets this machine hears, to its server: as they change, and again and again, as that may be lost
static void say_packet_types(purr_client *c)
{
    // In a match several servers run, one of them brings a player's packets: its home's, and the one that was before
    // is told that this machine hears nothing of it any more
    static const packet_port nothing = {0};
    const packet_port *port = c->packets ? c->packets : &nothing;
    if (c->packets_said == port->serial && (!port->type_count || c->now - c->packets_said_at < PACKETS_HEARD_EVERY)) return;
    uint8_t data[HEADER_BYTES + 1u + 4u * PURR_PACKET_TYPES];
    purr_writer w = {data, sizeof data, 0, false, false};
    authenticated_header(&w, MSG_PACKET_TYPES, c->cookie, c->nonce);
    purr_write_u8(&w, (uint8_t)port->type_count);
    for (uint32_t i = 0; i < port->type_count; i++) purr_write_u32(&w, port->types[i]);
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    c->packets_said = port->serial;
    c->packets_said_at = c->now;
}


// The words of a server that never answered, or stopped: where it was, and what to check
static void say_unanswered(purr_client *c, const double patience)
{
    char said[PURR_MESSAGE_BYTES];
    const char *at = c->server_name;
    if (c->welcomed) {
        if (at[0]) snprintf(said, sizeof said, "The host at %s stopped answering.", at);
        else snprintf(said, sizeof said, "The host stopped answering.");
    } else if (at[0]) {
        snprintf(said, sizeof said, "Nothing answered at %s for %d seconds. Check the host is running there, and that "
                 "the address and port are right.", at, (int)patience);
    } else {
        snprintf(said, sizeof said, "The host didn't answer for %d seconds. Check it is running, and that the address "
                 "and port are right.", (int)patience);
    }
    copy_message(c->message, said, PURR_MESSAGE_BYTES - 1u);
}

static void consensus_rest(purr_client *c);

static void go_offline(purr_client *c, const purr_disconnect_reason reason)
{
    consensus_rest(c);
    purr_preparation_free(c->preparation);
    c->preparation = NULL;
    purr_event_log_clear(&c->preparation_events);
    c->prepared_count = 0;
    c->early_count = c->early_number = 0;
    if (c->state == PURR_SESSION_OFFLINE) return;
    c->state = PURR_SESSION_OFFLINE;
    c->reason = reason;
}

// The world this machine is sent takes more memory than one may here (purr_memory_world_most). It would be no smaller
// sent again: the client leaves, and says why.
static void refuse_world(purr_client *c)
{
    if (c->state == PURR_SESSION_OFFLINE) return;
    const double most = (double)purr_memory_world_most() / (1024.0 * 1024.0);
    snprintf(c->message, sizeof c->message, "The host's world takes more memory than a match may have on this machine "
             "(%.1f %s). Join from one with more memory, or make the world smaller.",
             most < 1024.0 ? most : most / 1024.0, most < 1024.0 ? "MB" : "GB");
    if (!c->consensus && c->welcomed && c->desc.transport.send) { // So its place isn't kept, nor the world sent on
        uint8_t data[16];
        purr_writer w = {data, sizeof data, 0, false, false};
        authenticated_header(&w, MSG_BYE, c->cookie, c->nonce);
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    }
    go_offline(c, PURR_DISCONNECT_FAILED);
}

static uint32_t receive_blocks(const purr_client *c)
{
    return (c->chunk_count + RECEIVE_BLOCK - 1u) / RECEIVE_BLOCK;
}

static void free_snapshot_parts(purr_client *c)
{
    for (uint32_t i = 0; c->snapshot_parts && i < receive_blocks(c); i++) free(c->snapshot_parts[i]);
    free(c->snapshot_parts);
    c->snapshot_parts = NULL;
}

static void stop_receiving(purr_client *c)
{
    for (uint32_t i = 0; c->spares && i < c->spare_room; i++) free(c->spares[i]);
    free_snapshot_parts(c);
    free(c->snapshot);
    free(c->chunk_have);
    free(c->spares);
    free(c->spare_strides);
    c->snapshot = NULL;
    c->chunk_have = NULL;
    c->spares = NULL;
    c->spare_strides = NULL;
    c->spare_room = 0;
    c->receiving = false;
}

static void *world_at(const purr_client *c, uint32_t tick);

static download *download_by_number(purr_client *c, const uint32_t number)
{
    for (uint32_t i = 0; number && i < DOWNLOADS_MOST; i++) {
        if (c->downloads[i].number == number) return &c->downloads[i];
    }
    return NULL;
}

// Room for a download: a free slot, or else the oldest whole one's
static download *download_slot(purr_client *c)
{
    download *oldest = NULL;
    for (uint32_t i = 0; i < DOWNLOADS_MOST; i++) {
        download *d = &c->downloads[i];
        if (!d->number) return d;
        if (download_whole(d) && (!oldest || d->number < oldest->number)) oldest = d;
    }
    if (oldest) free_download(oldest);
    return oldest;
}

static void free_downloads(purr_client *c)
{
    for (uint32_t i = 0; i < DOWNLOADS_MOST; i++) free_download(&c->downloads[i]);
    c->download_done = 0;
}

static void stop_upload_client(purr_client *c)
{
    free(c->upload_sent);
    c->upload_sent = NULL;
    c->upload_number = 0;
    c->upload_chunks = 0;
}

// A download that's whole already: the bytes of this machine's own big
// command, once the server said which number it published it under
static void note_download(purr_client *c, const uint32_t number, const uint8_t *data, const uint32_t size)
{
    if (!number || download_by_number(c, number)) return;
    download *d = download_slot(c);
    if (!d) return;
    uint8_t *copy = malloc(size);
    if (!copy) return;
    memcpy(copy, data, size);
    *d = (download){number, size, chunks_of(size, c->part), chunks_of(size, c->part), copy, NULL};
}


static void release_view_world(purr_client *c, void **slot)
{
    void *world = *slot;
    if (!world) return;
    *slot = NULL;
    free_world(c->game, world);
    if (c->correction_spare_count < 2u) {
        memset(world, 0, c->game->world_size);
        c->correction_spare[c->correction_spare_count++] = world;
    } else {
        free(world);
    }
}

static void free_view_correction_spares(purr_client *c)
{
    for (uint32_t i = 0; i < c->correction_spare_count; i++) {
        free(c->correction_spare[i]);
        c->correction_spare[i] = NULL;
    }
    c->correction_spare_count = 0;
}

// An object another player's late input makes comes into being in a tick that was drawn without it. Where it began is
// kept as that tick runs again: the worlds of the ticks between may be gone by the time there's a correction
static void note_born(purr_client *c, const void *world, const uint32_t tick, const uint32_t ticks)
{
    if (!c->game->note_born || !c->desc.correct_views || !c->presented || c->correction_reset || tick > c->presented_tick) return;
    c->game->note_born(world, ticks, &c->born);
}

static void forget_born(purr_client *c)
{
    if (c->born) c->game->note_born(NULL, 0u, &c->born);
}

static bool anew_runs(const purr_client *c);

// Confirmed ticks can wait for the predicted ones after them to run again (rollback_pace), and those run beside the ones
// in use take their place later: what they made isn't drawn yet
static void settle_born(purr_client *c)
{
    if (!c->stale_pending && !anew_runs(c)) forget_born(c);
}

static void discard_view_correction(purr_client *c)
{
    release_view_world(c, &c->correction_before);
    release_view_world(c, &c->correction_previous);
    release_view_world(c, &c->correction_after);
    release_view_world(c, &c->correction_after_previous);
    c->correction_after_live = false;
    c->correction_after_prev_live = false;
    c->correction_pending = false;
    c->correction_reset = false;
}

static void reset_view_correction(purr_client *c)
{
    discard_view_correction(c);
    forget_born(c);
    c->presented = false;
    c->correction_pending = c->desc.correct_views != NULL;
    c->correction_reset = true;
}

static bool presented_retained(const purr_client *c)
{
    const uint32_t first = c->presented_previous ? c->presented_tick - 1u : c->presented_tick;
    return c->loaded && c->presented_tick <= c->ahead && first >= c->first_tick
        && (c->verified == 0u || first >= c->verified - 1u)
        && c->ahead - first < c->ring;
}

// Moves a world out of `c->worlds[slot]` into `*dst` and replaces the ring slot
// with a blank world, avoiding a cold copy_world for view correction snapshots.
static bool steal_ring_world(purr_client *c, const uint32_t slot, void **dst)
{
    void *blank = c->correction_spare_count ? c->correction_spare[--c->correction_spare_count]
        : calloc(1, c->game->world_size);
    if (!blank) {
        c->correction_reset = true;
        return false;
    }
    *dst = c->worlds[slot];
    c->worlds[slot] = blank;
    return true;
}

// Copies a still-in-ring endpoint only if finish_view_correction needs a
// separate before-snapshot for an endpoint that was never overwritten.
static bool copy_ring_world(purr_client *c, const uint32_t tick, void **dst)
{
    void *copy = c->correction_spare_count ? c->correction_spare[--c->correction_spare_count]
        : calloc(1, c->game->world_size);
    if (!copy) {
        c->correction_reset = true;
        return false;
    }
    c->game->copy_world(copy, world_at(c, tick));
    *dst = copy;
    return true;
}

// Called only for a replay overwrite, never ordinary advancement. Steal each
// old endpoint out of the ring once before its first overwrite in the update;
// an endpoint that is never overwritten stays in `c->worlds` until finished.
static void capture_view_correction(purr_client *c, const uint32_t tick)
{
    if (!c->desc.correct_views || !c->presented || c->correction_reset) return;
    const bool is_cur = tick == c->presented_tick;
    const bool is_prev = c->presented_previous && tick == c->presented_tick - 1u;
    if (!is_cur && !is_prev) return;
    if (!c->correction_pending) {
        c->correction_pending = true;
        if (!presented_retained(c)) {
            c->correction_reset = true;
            return;
        }
    }
    void **dst = is_cur ? &c->correction_before : &c->correction_previous;
    if (!*dst) (void)steal_ring_world(c, tick % c->ring, dst);
}

// Before freeing `c->worlds[tick % c->ring]` without replacing it (in-place
// replay skipping intermediate ticks), steal any correction endpoint still
// living in that ring slot — including when `tick` itself is that endpoint.
static void preserve_view_before_free(purr_client *c, const uint32_t tick)
{
    if (!c->correction_pending || c->correction_reset) return;
    const uint32_t slot = tick % c->ring;
    if (slot == c->presented_tick % c->ring) {
        if (!c->correction_before) (void)steal_ring_world(c, slot, &c->correction_before);
        else if (c->correction_after_live && !c->correction_after) (void)steal_ring_world(c, slot, &c->correction_after);
    }
    if (c->presented_previous && slot == (c->presented_tick - 1u) % c->ring) {
        if (!c->correction_previous) (void)steal_ring_world(c, slot, &c->correction_previous);
        else if (c->correction_after_prev_live && !c->correction_after_previous)
            (void)steal_ring_world(c, slot, &c->correction_after_previous);
    }
}

// Before overwriting `c->worlds[tick % c->ring]` for another tick,
// preserve any correction endpoint still living in that ring slot.
static void preserve_view_slot(purr_client *c, const uint32_t tick)
{
    if (!c->correction_pending || c->correction_reset) return;
    const uint32_t slot = tick % c->ring;
    if (tick != c->presented_tick && slot == c->presented_tick % c->ring) {
        if (!c->correction_before) (void)steal_ring_world(c, slot, &c->correction_before);
        else if (c->correction_after_live && !c->correction_after) (void)steal_ring_world(c, slot, &c->correction_after);
    }
    if (c->presented_previous && tick != c->presented_tick - 1u && slot == (c->presented_tick - 1u) % c->ring) {
        if (!c->correction_previous) (void)steal_ring_world(c, slot, &c->correction_previous);
        else if (c->correction_after_prev_live && !c->correction_after_previous)
            (void)steal_ring_world(c, slot, &c->correction_after_previous);
    }
}

// Before growing `c->worlds`, steal any correction endpoint older than `oldest`
// (which room_ahead does not copy into the resized ring).
static void preserve_view_before_grow(purr_client *c, const uint32_t oldest)
{
    if (!c->correction_pending || c->correction_reset) return;
    if (c->presented_tick < oldest) {
        const uint32_t slot = c->presented_tick % c->ring;
        if (!c->correction_before) (void)steal_ring_world(c, slot, &c->correction_before);
        else if (c->correction_after_live && !c->correction_after) (void)steal_ring_world(c, slot, &c->correction_after);
    }
    if (c->presented_previous && c->presented_tick - 1u < oldest) {
        const uint32_t slot = (c->presented_tick - 1u) % c->ring;
        if (!c->correction_previous) (void)steal_ring_world(c, slot, &c->correction_previous);
        else if (c->correction_after_prev_live && !c->correction_after_previous)
            (void)steal_ring_world(c, slot, &c->correction_after_previous);
    }
}

static const void *drawn_world(const purr_client *client, uint32_t tick);

// What there is to correct, once its worlds are as they'll be drawn: false for nothing
static bool view_correction_of(purr_client *c, purr_view_correction *out)
{
    if (!c->correction_pending) return false;
    if (!c->correction_reset) {
        if (!c->correction_before && !c->correction_previous) c->correction_reset = true;
        else {
            if (!c->correction_before) (void)copy_ring_world(c, c->presented_tick, &c->correction_before);
            if (!c->correction_reset && c->presented_previous && !c->correction_previous)
                (void)copy_ring_world(c, c->presented_tick - 1u, &c->correction_previous);
        }
    }
    const bool reset = c->correction_reset || !c->correction_before;
    const void *after = reset ? NULL : c->correction_after ? c->correction_after
        : c->correction_after_live ? world_at(c, c->presented_tick) : c->correction_before;
    const void *after_prev = reset || !c->presented_previous ? NULL
        : c->correction_after_previous ? c->correction_after_previous
        : c->correction_after_prev_live ? world_at(c, c->presented_tick - 1u) : c->correction_previous;
    *out = (purr_view_correction){
        .before = reset ? NULL : c->correction_before,
        .before_previous = reset ? NULL : c->correction_previous,
        .after = after,
        .after_previous = after_prev,
        .tick = c->presented_tick,
        .alpha = c->presented_alpha,
        .reset = reset,
        .beside = c->beside,
        .born = reset ? NULL : c->born,
    };
    if (!reset && c->game->predict_far && c->presented_view.valid) {
        const uint32_t shown = (uint32_t)c->presented_view.tick;
        if (c->correction_after_live && !c->correction_after && c->presented_tick <= c->verified)
            out->after = drawn_world(c, c->presented_tick);
        if (shown >= c->first_tick && shown <= c->verified && c->ahead - shown < c->ring) {
            out->verified = world_at(c, shown);
            if (shown > c->first_tick && c->ahead - shown + 1u < c->ring) out->verified_previous = world_at(c, shown - 1u);
            out->verified_alpha = c->presented_view.alpha;
        }
    }
    return true;
}

static void finish_view_correction(purr_client *c)
{
    purr_view_correction correction;
    if (view_correction_of(c, &correction)) {
        if (c->desc.correct_views) c->desc.correct_views(c->desc.user, &correction);
        discard_view_correction(c);
    }
    settle_born(c);
}

// Reconstructed endpoints stay in `c->worlds` until finish_view_correction
// unless a catch-up update reuses their ring slot (preserve_view_slot).
static void finish_view_rewrite(purr_client *c, const uint32_t tick)
{
    if (!c->correction_pending || c->correction_reset) return;
    if (tick == c->presented_tick) {
        release_view_world(c, &c->correction_after);
        c->correction_after_live = true;
    } else if (c->presented_previous && tick == c->presented_tick - 1u) {
        release_view_world(c, &c->correction_after_previous);
        c->correction_after_prev_live = true;
    }
}

static void drop_base(purr_client *c)
{
    if (!c->loaded) { purr_preparation_free(c->preparation); c->preparation = NULL; }
    free_world(c->game, c->base);
    free(c->base);
    c->base = NULL;
    c->answered = false;
}

static void drop_had(purr_client *c)
{
    free_world(c->game, c->had);
    free(c->had);
    c->had = NULL;
}

// The last projection loaded (load_snapshot), with its build's code, before a
// build changes and when the client goes.
static void drop_taken(purr_client *c)
{
    free_world(c->game, c->taken_world);
    free(c->taken_world);
    free(c->taken_bytes);
    c->taken_world = NULL;
    c->taken_bytes = NULL;
    c->taken_size = 0;
    free(c->repair_candidate);
    c->repair_candidate = NULL;
    c->repair_candidate_size = c->repair_candidate_target = 0;
    free_world(c->game, c->repair_candidate_world);
    free(c->repair_candidate_world);
    c->repair_candidate_world = NULL;
    c->repair_candidate_waiting = false;
    drop_own_run(c->game, &c->own);
    free_world(c->game, c->far_drawn);
    free(c->far_drawn);
    c->far_drawn = NULL;
    c->far_drawn_update = 0;
}

static void read_frame_names(const purr_client *c, pending_frame *f);
static int apply_frame_to(purr_client *c, void *world, const pending_frame *f, bool record, uint64_t *computed);

static void drop_differences(purr_client *c)
{
    free_world(c->game, c->differed_mine);
    free(c->differed_mine);
    free_world(c->game, c->differed_theirs);
    free(c->differed_theirs);
    c->differed_mine = c->differed_theirs = NULL;
    c->differed_waiting = c->differed_ready = c->differed_ran = false;
}

// Its own world of `tick`, which came out otherwise than the server's: kept until the server's world comes
static void keep_difference(purr_client *c, const uint32_t tick)
{
    if (!c->keep_differences || c->differed_waiting) return; // The first tick that differed is the one to see
    if (!c->differed_mine) c->differed_mine = purr_alloc_zeroed(1, c->game->world_size);
    c->game->copy_world(c->differed_mine, world_at(c, tick));
    c->differed_tick = c->differed_mine_tick = tick;
    c->differed_waiting = true;
    c->differed_ready = false;
}

// The server's world of `tick` came: its own kept one run on to it with the frames it has, without what they send,
// both handed over (purr_client_difference_of). NULL for its own where a frame isn't there whole.
static void compare_difference(purr_client *c, const void *theirs, const uint32_t tick)
{
    if (!c->differed_waiting) return;
    const purr_game *g = c->game;
    c->differed_waiting = false;
    bool ran = c->differed_mine_tick <= tick && tick - c->differed_mine_tick < c->w.history;
    while (ran && c->differed_mine_tick < tick) {
        const uint32_t at = c->differed_mine_tick;
        pending_frame *frame = &c->frames[at % c->w.history];
        ran = frame->tick == at && frame->data && frame->had == frame->pieces;
        if (ran && !frame->read) read_frame_names(c, frame);
        ran = ran && !frame->invalid && !(frame->data[8] & FRAME_REPAIR);
        for (uint32_t i = 0; ran && i < frame->name_count; i++) {
            const download *d = download_by_number(c, frame->names[i]);
            ran = d && download_whole(d);
        }
        ran = ran && !(g->prepare_pending && g->prepare_pending(c->differed_mine));
        purr_engine_of(g)->ticks_settle(); // As in server_tick
        ran = ran && apply_frame_to(c, c->differed_mine, frame, false, NULL) >= 0;
        if (ran) c->differed_mine_tick++;
    }
    if (!c->differed_theirs) c->differed_theirs = purr_alloc_zeroed(1, g->world_size);
    g->copy_world(c->differed_theirs, theirs);
    c->differed_compared = tick;
    c->differed_ran = ran;
    c->differed_ready = true;
}

void purr_client_keep_differences(purr_client *c, const bool on)
{
    if (!c || c->keep_differences == on) return;
    c->keep_differences = on;
    if (!on) drop_differences(c);
}

bool purr_client_difference_of(purr_client *c, purr_client_difference *out)
{
    if (out) *out = (purr_client_difference){0};
    if (!c || !c->differed_ready) return false;
    c->differed_ready = false;
    if (out) {
        *out = (purr_client_difference){.tick = c->differed_tick, .compared = c->differed_compared,
                                        .mine = c->differed_ran ? c->differed_mine : NULL, .theirs = c->differed_theirs};
    }
    return true;
}

static void drop_repair_candidate(purr_client *c)
{
    free(c->repair_candidate);
    c->repair_candidate = NULL;
    c->repair_candidate_size = c->repair_candidate_target = 0;
    free_world(c->game, c->repair_candidate_world);
    free(c->repair_candidate_world);
    c->repair_candidate_world = NULL;
    c->repair_candidate_waiting = false;
}

static bool copy_repair_candidate(purr_client *c, uint32_t target);

// Whether it can start the match itself, to have a world to build the
// server's from.
static bool can_start(const purr_client *c)
{
    return !c->game->client_state && c->game->pure_start && !c->loaded && !c->base && !c->base_failed && !c->mirror;
}

// The world to build the one at `tick` from: the one it was given, until it
// has its own, then its own nearest that tick; with neither, the match as it
// started (`kind`, `dt`, `seed` and `given`, see SEND_HASHES). NULL for none,
// after one built from it came out wrong.
#define BASE_TICKS 2u // Ticks run on a match it started itself, to build the server's from (run_base)
static const void *base_for(purr_client *c, const uint32_t tick, const uint8_t kind, const float dt, const uint32_t seed,
                            const void *given)
{
    const purr_game *g = c->game;
    if (c->base_failed) {
        drop_base(c);
        return NULL;
    }
    if (!c->loaded && (c->base || !can_start(c) || kind == START_UNKNOWN)) return c->base;
    if (!c->base) c->base = calloc(1, g->world_size);
    if (!c->base) return NULL;
    c->base_ticks = c->loaded ? 0u : BASE_TICKS;
    if (c->loaded) {
        const uint32_t t = tick < c->verified ? c->verified : tick > c->ahead ? c->ahead : tick;
        g->copy_world(c->base, world_at(c, t));
    } else if (kind == START_GIVEN && g->start_size) {
        // The start's bytes are wherever they came in a message, and the game
        // reads them as the value they are: from memory aligned for one
        void *start = purr_alloc(g->start_size);
        memcpy(start, given, g->start_size);
        g->start(c->base, dt, start, seed);
        free(start);
    } else {
        g->start(c->base, dt, NULL, seed);
    }
    return c->base;
}

// A match's start holds what its scene says and none of what its systems make of that: the first tick makes the
// physics' shapes, which for a level's meshes and terrain are megabytes, and cooks them the same on every machine.
// So the match it started itself runs its first ticks, with nobody in them, before it's compared: the server sends
// what became of the level since, not the level. A second tick for what the first one spawned. The world is only what
// the server's is built from, whose hash is checked, so a match that went another way costs bytes and nothing else.
static void run_base(purr_client *c)
{
    const purr_game *g = c->game;
    purr_engine_of(g)->ticks_settle(); // As in server_tick
    while (c->base_ticks && c->snapshot_tick > BASE_TICKS - c->base_ticks) {
        if (g->prepare_pending && g->prepare_pending(c->base)) break; // It loads a scene: no tick runs before that's in
        g->tick(c->base, c->desc.jobs);
        c->base_ticks--;
    }
    c->base_ticks = 0;
}

// The hashes of the world at snapshot_tick came: which of its pages the world
// it builds it from lacks, which it tells the server until the world comes.
static void answer_hashes(purr_client *c)
{
    const purr_game *g = c->game;
    // How the match started, then the hashes
    purr_reader r = {c->snapshot, c->snapshot_size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    const uint32_t dt_bits = purr_read_u32(&r);
    const uint32_t seed = g->seeded ? purr_read_u32(&r) : 0u;
    const uint8_t *given = kind == START_GIVEN ? purr_read_bytes(&r, g->start_size) : NULL;
    float dt;
    memcpy(&dt, &dt_bits, 4);
    const void *base = r.failed || kind > START_GIVEN ? NULL : base_for(c, c->snapshot_tick, kind, dt, seed, given);
    if (base && !purr_preparation_update(&c->preparation, g, c->base, c->desc.jobs, NULL)) return;
    if (base) run_base(c);
    c->lacks_size = base && g->need_pages
                      ? g->need_pages(base, c->snapshot + r.at, c->snapshot_size - r.at, c->lacks, LACKS_BYTES)
                      : 0u;
    c->answered = true;
    c->answered_tick = c->snapshot_tick;
    c->answered_number = c->snapshot_number;
    c->got_number = c->snapshot_number;
    stop_receiving(c);
}

static void answer_client_hashes(purr_client *c)
{
    // Retain a same-tick canonical comparison independently of the mutable
    // prediction ring. It is only a compression base, never a verified world.
    const bool ready = copy_repair_candidate(c, c->snapshot_tick);
    if (!ready && c->repair_candidate_waiting && c->now - c->repair_candidate_started < 1.0) return;
    if (!purr_recipient_needs(ready ? c->repair_candidate : NULL, ready ? c->repair_candidate_size : 0u,
            c->snapshot, c->snapshot_size, c->lacks, LACKS_BYTES, &c->lacks_size)) {
        c->got_number = c->snapshot_number;
        stop_receiving(c);
        drop_repair_candidate(c);
        c->repair_tick = 0;
        c->need_snapshot = true;
        return;
    }
    c->answered = true;
    c->answered_tick = c->snapshot_tick;
    c->answered_number = c->snapshot_number;
    c->got_number = c->snapshot_number;
    stop_receiving(c);
}

// The time this update's datagrams say they were sent: as the server echoes
// it, and remembered with when that is by the transport's clock.
static uint16_t said_time(purr_client *c)
{
    const uint16_t said = millis16(c->now);
    const uint32_t at = c->sent_count++ % SENT_TIMES;
    c->sent[at].said = said;
    c->sent[at].at = clock_of(&c->desc.transport, c->now);
    return said;
}

// The server echoed a time this machine said, `held_ms` after it arrived
// there. From the update that said it to this one is what an answer takes to
// be read, which is what the client waits by. The ping is the network's part
// of it: from when it was sent to when the answer arrived, by the transport's
// clock, less what the server held it. So it counts no wait for an update, on
// either machine: two players at one desk have a ping of about nothing,
// whatever their frame rates.
static void measure(purr_client *c, const uint16_t echo, const uint32_t held_ms)
{
    if (!echo) return;
    c->rtt_ms = millis_since(c->now, echo);
    double trip = (double)c->rtt_ms / 1000.0;
    for (uint32_t i = 0; i < SENT_TIMES && i < c->sent_count; i++) { // The newest that said so
        const uint32_t at = (c->sent_count - 1u - i) % SENT_TIMES;
        if (c->sent[at].said != echo) continue;
        trip = c->arrived - c->sent[at].at;
        break;
    }
    const double ping = trip - (double)held_ms / 1000.0;
    c->ping_ms = ping > 0.0 ? (uint32_t)(ping * 1000.0 + 0.5) : 0u;
}

static void load_snapshot(purr_client *c);
static bool world_kept(const purr_client *c, uint32_t tick);
static uint32_t first_kept(const purr_client *c);

// Whether what player `slot` presses can change predicted tick `tick`: not where all of theirs is left out of it as far
static bool plays_near(const purr_client *c, const uint32_t tick, const uint32_t slot)
{
    return tick < c->far_from || slot >= c->players || purr_players_has(&c->near_players, slot);
}

// session_anew.h's, which is further on
static bool anew_runs(const purr_client *c);
static bool anew_turned(const purr_client *c);
static void anew_turn(purr_client *c);
static const void *confirmed_world(const purr_client *c);
static void anew_drop(purr_client *c);
static purr_event_log *anew_hearing(purr_client *c, uint32_t tick);
static purr_event_log *anew_own(purr_client *c, uint32_t tick);
#include "session_early.h"

static void predict_from(purr_client *c, uint32_t from);

#include "session_arriving.h"

static bool client_windows(purr_client *c, const uint32_t tick_rate)
{
    if (c->frames) return true;
    c->w = windows_for(tick_rate);
    c->frames = calloc(c->w.history, sizeof *c->frames);
    c->input_tick = malloc(c->w.inputs * sizeof *c->input_tick);
    c->input_size = calloc(c->w.inputs, sizeof *c->input_size);
    c->inputs = malloc((size_t)c->w.inputs * (c->game->max_input_bytes ? c->game->max_input_bytes : 1u));
    if (!c->frames || !c->input_tick || !c->input_size || !c->inputs) {
        go_offline(c, PURR_DISCONNECT_FAILED);
        return false;
    }
    for (uint32_t i = 0; i < c->w.inputs; i++) c->input_tick[i] = UINT32_MAX;
    // A tick it remembers is one it ran and hasn't had confirmed: as many as it has snapshots at most
    if (c->desc.events) purr_hearing_init(&c->hearing, worlds_most(c->w), c->desc.events);
    return true;
}

static void begin_transfer(purr_client *c, const uint32_t tick, const uint32_t number, const uint8_t kind,
                           const bool stream, const bool edit, const bool events, const uint32_t size, const uint32_t chunks,
                           const uint32_t cut, const bool rewind)
{
    if (kind != SEND_CLIENT_PATCH) {
        drop_repair_candidate(c);
        c->repair_candidate_started = c->now;
    }
    if (c->mirror && c->mirror->game == c->game) {
        // On the server's machine the world is here already: its own is the
        // server's as it is now, and it says it has what was sent whole
        stop_receiving(c);
        c->snapshot_number = number;
        if (c->loaded) {
            c->got_number = number;
            return;
        }
        c->snapshot_tick = c->mirror->tick;
        c->snapshot_kind = kind;
        c->snapshot_events = false;
        load_snapshot(c);
        return;
    }
    stop_receiving(c);
    if (size > purr_memory_world_most()) { // Loaded, it's no smaller than this
        refuse_world(c);
        return;
    }
    c->chunk_count = chunks;
    if (size <= RECEIVE_AT_ONCE) c->snapshot = malloc(size ? size : 1u);
    else c->snapshot_parts = calloc(receive_blocks(c), sizeof *c->snapshot_parts);
    c->chunk_have = calloc(chunks ? chunks : 1u, 1);
    if ((!c->snapshot && !c->snapshot_parts) || !c->chunk_have) {
        stop_receiving(c);
        return;
    }
    c->history_cut = cut;
    if (rewind) {
        c->need_snapshot = true; // Keep asking through the hash offer. The server changed the world.
        c->journal_restart = true; // Even if it replaced the last recorded tick
    }
    c->receiving = true;
    c->snapshot_tick = tick;
    c->snapshot_number = number;
    c->snapshot_kind = kind;
    c->snapshot_stream = stream;
    c->snapshot_edit = edit;
    c->snapshot_events = events;
    c->snapshot_size = size;
    c->chunks_had = 0;
}

static bool on_welcome(purr_client *c, purr_reader *r)
{
    const uint32_t nonce = purr_read_u32(r);
    const uint32_t player = purr_read_varint(r);
    const uint8_t flags = purr_read_u8(r);
    const uint32_t tick_rate = purr_read_u32(r);
    const uint32_t server_tick = purr_read_u32(r);
    const uint32_t tick = purr_read_u32(r);
    const uint32_t number = purr_read_u32(r);
    const uint8_t kind = purr_read_u8(r);
    const uint32_t size = purr_read_u32(r);
    const uint32_t chunks = purr_read_u32(r);
    const uint16_t their_time = purr_read_u16(r);
    const uint16_t echo = purr_read_u16(r);
    const uint16_t held = purr_read_u16(r);
    const uint64_t cookie = purr_read_u64(r);
    const uint16_t limit = purr_read_u16(r);
    const uint32_t cut = (flags & WELCOME_CUT) ? purr_read_u32(r) : 0u;
    if (number && cut > tick) return false;
    // The longest datagram is the server's to say, no longer than this machine's network carries, and one number
    // for as long as the connection lasts: every part's length goes by it
    if (r->failed || r->at != r->size || nonce != c->nonce || !cookie || (c->welcomed && cookie != c->cookie)
        || player >= c->players || tick_rate == 0 || tick_rate > PURR_TICK_RATE_MOST || kind >= SEND_CLIENT_REPAIR
        || (number && ((kind >= SEND_CLIENT_WORLD) != (c->game->client_state != NULL)))
        || ((flags & WELCOME_EVENTS) && kind != SEND_WORLD && kind != SEND_CLIENT_WORLD)
        || limit < PURR_NET_MTU_LEAST || limit > limit_of(&c->desc.transport) || (c->welcomed && limit != c->limit)
        || chunks != chunks_of(size, limit - PART_ROOM)) return false;
    if (!client_windows(c, tick_rate)) return false;
    if (!c->welcomed) early_start(c);
    c->welcomed = true;
    c->limit = limit;
    c->part = limit - PART_ROOM;
    c->cookie = cookie;
    c->player = player;
    c->server_input_mine = (flags & 1u) != 0;
    c->tick_rate = tick_rate;
    c->guess = guess_ticks(c->desc.guess_seconds, tick_rate);
    if (server_tick > c->server_tick) c->server_tick = server_tick;
    c->their_time = their_time;
    c->echo_valid = false;
    c->echo_has_input_base = false;
    measure(c, echo, held);
    // A world it doesn't have yet: the first, a newer one after it went wrong,
    // or one past all it ran, when it fell behind further than the server
    // keeps ticks. Something it had whole, it had: what's after it is newer.
    // And a whole projection whenever the server starts one, asked for or not
    // (its build changed under a repair it was comparing, a repair it couldn't
    // make, a player too far behind): from then the server sends this machine
    // no tick before it and answers no repair until it's had, so one newer
    // than all this machine was sent is taken, though it ran past its tick and
    // thinks its own world sound. Refused, it would be sent for good.
    // Continue From Here replaces the world even at the last verified tick. Take both the hash offer
    // and its pages, even if prediction already ran past the server.
    const bool rewind = (flags & WELCOME_REWIND) != 0;
    const bool restarted = (rewind || kind == SEND_CLIENT_WORLD) && number && c->loaded && tick >= c->verified;
    const bool wanted = !c->loaded || (c->need_snapshot && tick >= c->verified) || tick > c->ahead || restarted;
    // One older than what's being received came late: the server stopped
    // sending it when it started this one. Taken, the chunks had of this one
    // would go, which the server heard it has and doesn't send again.
    if (!wanted || number <= c->got_number || (c->receiving && number <= c->snapshot_number)) return true;
    begin_transfer(c, tick, number, kind, (flags & 2u) != 0, (flags & WELCOME_EDIT) != 0, (flags & WELCOME_EVENTS) != 0, size,
                   chunks, cut, rewind);
    return true;
}

// Where a chunk of what's being received goes, or is once it came: NULL where there's no memory for it
static uint8_t *chunk_at(purr_client *c, const uint32_t index)
{
    if (c->snapshot) return c->snapshot + (size_t)index * c->part;
    uint8_t **block = &c->snapshot_parts[index / RECEIVE_BLOCK];
    if (!*block) *block = malloc((size_t)RECEIVE_BLOCK * c->part);
    return *block ? *block + (size_t)(index % RECEIVE_BLOCK) * c->part : NULL;
}

// Everything came: in one piece, each block let go of once it's there
static bool join_parts(purr_client *c)
{
    if (c->snapshot) return true;
    c->snapshot = malloc(c->snapshot_size);
    if (!c->snapshot) return false;
    const uint32_t block = RECEIVE_BLOCK * c->part;
    for (uint32_t i = 0, at = 0; at < c->snapshot_size; i++) {
        const uint32_t left = c->snapshot_size - at, n = left < block ? left : block;
        memcpy(c->snapshot + at, c->snapshot_parts[i], n);
        free(c->snapshot_parts[i]);
        c->snapshot_parts[i] = NULL;
        at += n;
    }
    free_snapshot_parts(c);
    return true;
}

static void received_whole(purr_client *c)
{
    if (!join_parts(c)) {
        stop_receiving(c);
        refuse_world(c);
        return;
    }
    if (c->snapshot_kind == SEND_HASHES) answer_hashes(c);
    else if (c->snapshot_kind == SEND_CLIENT_HASHES) answer_client_hashes(c);
    else load_snapshot(c);
}

// The one chunk a spare is of that hasn't come, if there's one and the spare has: the spare with its other chunks
// XORed out of it. A chunk shorter than a whole one (the last) has to leave zeros after its bytes, or the spare
// wasn't of these chunks and nothing is taken (what's taken is checked as any transfer is, by what it loads to).
static void take_spare(purr_client *c, const uint32_t block, const uint32_t group)
{
    const uint32_t first = block * SPARE_BLOCK;
    if (!c->spares || first >= c->chunk_count) return;
    const uint32_t count = c->chunk_count - first < SPARE_BLOCK ? c->chunk_count - first : SPARE_BLOCK;
    const uint32_t stride = c->spare_strides[block];
    const uint8_t *spare = stride && group < stride ? c->spares[block * SPARE_MOST + group] : NULL;
    if (!spare) return;
    uint32_t lacking = UINT32_MAX;
    for (uint32_t i = first + group; i < first + count; i += stride) {
        if (c->chunk_have[i]) continue;
        if (lacking != UINT32_MAX) return; // Two or more: the spare can't say which is which
        lacking = i;
    }
    if (lacking == UINT32_MAX) return;
    const uint32_t part = c->part;
    uint8_t made[CHUNK];
    memcpy(made, spare, part);
    for (uint32_t i = first + group; i < first + count; i += stride) {
        if (i == lacking) continue;
        const uint32_t from = i * part;
        const uint32_t size = c->snapshot_size - from < part ? c->snapshot_size - from : part;
        const uint8_t *had = chunk_at(c, i);
        for (uint32_t k = 0; k < size; k++) made[k] ^= had[k];
    }
    const uint32_t from = lacking * part;
    const uint32_t size = c->snapshot_size - from < part ? c->snapshot_size - from : part;
    for (uint32_t k = size; k < part; k++) if (made[k]) return;
    uint8_t *to = chunk_at(c, lacking);
    if (!to) return;
    memcpy(to, made, size);
    c->chunk_have[lacking] = 1;
    c->world_bytes += size;
    if (++c->chunks_had == c->chunk_count) received_whole(c);
}

static void on_chunk(purr_client *c, purr_reader *r)
{
    const uint8_t flags = purr_read_u8(r);
    if (r->failed || (flags & ~(CHUNK_REPAIR_MASK | CHUNK_REPAIR_STREAM | CHUNK_MULTI | CHUNK_HAS_INDEX))) return;
    const uint8_t repair_code = flags & CHUNK_REPAIR_MASK;
    uint32_t number = 0, index = 0, size = 0;
    const uint8_t *bytes = NULL;
    if (repair_code) {
        const bool multi = (flags & CHUNK_MULTI) != 0;
        const bool has_index = (flags & CHUNK_HAS_INDEX) != 0;
        if (!multi && has_index) return;
        number = purr_read_varint(r);
        const uint32_t tick = purr_read_varint(r);
        const uint32_t declared_total = multi ? purr_read_varint(r) : 0u;
        index = has_index ? purr_read_varint(r) : 0u;
        if (r->failed || (has_index && index == 0u) || r->at >= r->size) return;
        size = r->size - r->at;
        bytes = purr_read_bytes(r, size);
        if (!bytes || !size || size > c->part) return;
        const uint8_t kind = (uint8_t)(SEND_CLIENT_REPAIR + repair_code - 1u);
        const bool stream = (flags & CHUNK_REPAIR_STREAM) != 0;
        const uint32_t total_size = multi ? declared_total : size;
        if (multi && total_size <= c->part) return;
        const uint32_t chunks = chunks_of(total_size, c->part);
        if (!c->game->client_state || !number || !total_size || tick < c->history_cut || index >= chunks) return;
        const uint32_t from = index * c->part;
        const uint32_t remaining = total_size - from;
        if (size != (remaining < c->part ? remaining : c->part)) return;
        if (number <= c->got_number || (c->receiving && number < c->snapshot_number)) return;
        if (c->receiving && number == c->snapshot_number) {
            if (kind != c->snapshot_kind || tick != c->snapshot_tick || total_size != c->snapshot_size
                || stream != c->snapshot_stream) return;
        } else {
            if (!c->loaded || tick <= c->verified) return;
            if (kind == SEND_CLIENT_PATCH && (!c->answered || c->answered_tick != tick
                || number != c->answered_number + 1u || c->repair_candidate_target != tick)) return;
            if (tick > c->server_tick) c->server_tick = tick;
            begin_transfer(c, tick, number, kind, stream, false, false, total_size, chunks, c->history_cut, false);
            if (!c->receiving) return;
        }
    } else {
        if (flags != 0u) return;
        number = purr_read_u32(r);
        index = purr_read_u32(r);
        size = purr_read_u16(r);
        bytes = purr_read_bytes(r, size);
        if (!bytes || r->failed || r->at != r->size || !size || size > c->part) return;
        if (!c->receiving || number != c->snapshot_number) {
            if (!c->game->client_state || number <= c->got_number || (c->receiving && number < c->snapshot_number)
                || number < c->early_number) return;
            if (number != c->early_number) { c->early_number = number; c->early_count = 0; }
            for (uint32_t i = 0; i < c->early_count; i++) if (c->early_chunks[i].index == index) return;
            if (c->early_count == CHUNKS_PER_UPDATE) return;
            if (!c->early_chunks) {
                c->early_chunks = malloc(CHUNKS_PER_UPDATE * sizeof *c->early_chunks);
                if (!c->early_chunks) return;
            }
            early_chunk *chunk = &c->early_chunks[c->early_count++];
            chunk->index = index;
            chunk->size = (uint16_t)size;
            memcpy(chunk->bytes, bytes, size);
            return;
        }
        if (c->snapshot_kind >= SEND_CLIENT_REPAIR) return;
    }
    if (index >= c->chunk_count || c->chunk_have[index]) return;
    const uint32_t from = index * c->part;
    const uint32_t remaining = c->snapshot_size - from;
    if (size != (remaining < c->part ? remaining : c->part)) return;
    uint8_t *to = chunk_at(c, index);
    if (!to) return; // It isn't said to have come, so it's sent again
    memcpy(to, bytes, size);
    c->chunk_have[index] = 1;
    c->world_bytes += size;
    if (++c->chunks_had == c->chunk_count) received_whole(c);
    else if (c->spare_strides && c->spare_strides[index / SPARE_BLOCK]) {
        take_spare(c, index / SPARE_BLOCK, index % SPARE_BLOCK % c->spare_strides[index / SPARE_BLOCK]);
    }
}

// A spare chunk of what's being received (MSG_SPARE): kept, and the one chunk it's of that hasn't come made from
// it and the rest as soon as there's only one. Its numbers are the server's to say, within what a block of this
// transfer can have; one that says another stride than its block's first is left.
static void on_spare(purr_client *c, purr_reader *r)
{
    const uint32_t number = purr_read_u32(r);
    const uint32_t first = purr_read_u32(r);
    const uint32_t stride = purr_read_u8(r);
    const uint32_t group = purr_read_u8(r);
    const uint8_t *bytes = purr_read_bytes(r, c->part);
    if (!bytes || r->at != r->size || !c->receiving || number != c->snapshot_number || c->chunk_count < SPARE_LEAST
        || first % SPARE_BLOCK || first >= c->chunk_count) return;
    const uint32_t count = c->chunk_count - first < SPARE_BLOCK ? c->chunk_count - first : SPARE_BLOCK;
    const uint32_t block = first / SPARE_BLOCK, blocks = (c->chunk_count + SPARE_BLOCK - 1u) / SPARE_BLOCK;
    if (!stride || stride > SPARE_MOST || stride > count || group >= stride) return;
    if (!c->spares) {
        c->spares = calloc((size_t)blocks * SPARE_MOST, sizeof *c->spares);
        c->spare_strides = calloc(blocks, 1);
        if (!c->spares || !c->spare_strides) {
            free(c->spares);
            free(c->spare_strides);
            c->spares = NULL;
            c->spare_strides = NULL;
            return;
        }
        c->spare_room = blocks * SPARE_MOST;
    }
    if (c->spare_strides[block] && c->spare_strides[block] != stride) return;
    uint8_t **slot = &c->spares[block * SPARE_MOST + group];
    if (*slot) return;
    *slot = malloc(c->part);
    if (!*slot) return;
    memcpy(*slot, bytes, c->part);
    c->spare_strides[block] = (uint8_t)stride;
    take_spare(c, block, group);
}

static void take_early_chunks(purr_client *c)
{
    if (!c->early_count || !c->receiving || c->snapshot_number != c->early_number) return;
    const uint32_t count = c->early_count;
    c->early_count = 0;
    for (uint32_t i = 0; i < count && c->receiving; i++) {
        const early_chunk *chunk = &c->early_chunks[i];
        uint8_t bytes[CHUNK + 11u];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        purr_write_u8(&w, 0u);
        purr_write_u32(&w, c->early_number);
        purr_write_u32(&w, chunk->index);
        purr_write_u16(&w, chunk->size);
        purr_write_bytes(&w, chunk->bytes, chunk->size);
        purr_reader r = {bytes, w.size, 0, false};
        on_chunk(c, &r);
    }
}

// The server said how long this machine's input for the last tick it ran waited, once for each tick, about its clock as it
// is (early_settled).
//
// Late, it's told in whole ticks, a hair or all of one: taken as a quarter of the last, so what was a hair late moves the
// clock by little, and what was more is late again and moves it on. Several late in a row are a network that got worse, and
// taken as all of it. A tick it sampled none for is one its clock got to when the server had run it: that says no more than
// that it's late, however long it has been.
static void note_early(purr_client *c, const uint32_t server_tick, int32_t wait)
{
    if (c->early_settling || c->now < c->hold_until || server_tick <= c->early_tick) return;
    if (c->early_heard_of && server_tick <= c->early_heard) return;
    if (server_tick - 1u >= c->held_from && server_tick - 1u < c->held_to) return; // It chose to have none for it
    if (server_tick - 1u >= c->stood_from && server_tick - 1u < c->stood_to) return;
    const int32_t tick = (int32_t)(WAITS / (double)c->tick_rate + 0.5);
    const bool sampled = c->input_tick[(server_tick - 1u) % c->w.inputs] == server_tick - 1u;
    if (c->catching_up && !sampled) return; // It was left out, as it couldn't be in time (skip_old_inputs)
    if (wait < 0) {
        const int32_t last = ++c->early_missed > 3u ? tick : tick / 4;
        wait = sampled && wait < -tick ? wait + tick - last : -last - 1;
    } else c->early_missed = 0;
    if (c->early_since < c->early_from + EARLY_START && c->now >= c->early_from + EARLY_START) c->early_heard_of = 0;
    if (!c->early_heard_of) c->early_since = c->now;
    const uint32_t at = c->early_heard_of++ % EARLY_WAITS;
    c->early_waits[at] = (float)((double)wait - c->early_ahead);
    // (One it sampled none for says nothing of what the network takes)
    c->early_reaches[at] = sampled ? c->early_waits[at] + c->early_lags[(server_tick - 1u) % EARLY_WAITS] : (float)WAIT_MOST;
    c->early_ticks[at] = server_tick - 1u;
    c->early_by[at] = sampled ? c->early_at[(server_tick - 1u) % EARLY_WAITS] + (double)wait / WAITS : 0.0;
    c->early_heard = server_tick;
    c->early_fresh = true;
}

// The least of `waits`, the newest it heard, by its clock as it is and in WAITS: but for the one in EARLY_LATE_ONE_IN
// that's least, where it `shares`
static double early_kept(const purr_client *c, const float *waits, const bool shares)
{
    const uint32_t most = (uint32_t)(EARLY_KEEP * (double)c->tick_rate);
    uint32_t count = c->early_heard_of < EARLY_WAITS ? c->early_heard_of : EARLY_WAITS;
    if (count > most && most) count = most;
    float least[EARLY_WAITS / EARLY_LATE_ONE_IN + 1u]; // The least of them, in order, as many as it goes by
    const uint32_t kept = (shares ? count / EARLY_LATE_ONE_IN : 0u) + 1u;
    uint32_t has = 0;
    for (uint32_t i = 0; i < count; i++) {
        const float wait = waits[(c->early_heard_of - 1u - i) % EARLY_WAITS];
        if (has == kept && wait >= least[kept - 1u]) continue;
        uint32_t at = has < kept ? has++ : kept - 1u;
        for (; at && least[at - 1u] > wait; at--) least[at] = least[at - 1u];
        least[at] = wait;
    }
    return (double)least[kept - 1u] + c->early_ahead;
}

static void on_server(purr_client *c, purr_reader *r)
{
    const uint16_t their_time = purr_read_u16(r);
    const uint16_t echo = purr_read_u16(r);
    const uint8_t sflags = purr_read_u8(r);
    if (sflags & ~(SERVER_HAS_HELD | SERVER_HAS_UPLOAD | SERVER_HAS_WAITED | SERVER_PIECES_MASK
                   | SERVER_ECHO_OK | SERVER_HAS_INPUT_BASE | SERVER_OWES)) return;
    const uint32_t held = (sflags & SERVER_HAS_HELD) ? purr_read_varint(r) : 0u;
    const uint32_t owes = (sflags & SERVER_OWES) ? purr_read_varint(r) : 0u;
    const uint32_t server_tick = purr_read_varint(r);
    const int32_t early = read_signed(r); // Its newest input, from the server's tick
    const bool has_waited = (sflags & SERVER_HAS_WAITED) != 0;
    const int32_t waited = has_waited ? read_signed(r) : (c->waited_known ? c->waited : WAIT_UNKNOWN);
    // What the server has of this machine's upload (see start_server_packet)
    uint8_t upload_state = UPLOAD_NONE;
    uint32_t upload_number = 0;
    uint32_t upload_ack = 0;
    uint64_t upload_mask = 0;
    uint32_t upload_published = 0;
    if (sflags & SERVER_HAS_UPLOAD) {
        if (!c->game->command) return;
        upload_state = purr_read_u8(r);
        if (upload_state == UPLOAD_PART) {
            upload_number = purr_read_varint(r);
            upload_ack = purr_read_varint(r);
            upload_mask = purr_read_u64(r);
        } else if (upload_state == UPLOAD_WHOLE) {
            upload_number = purr_read_varint(r);
            upload_published = purr_read_varint(r);
        } else {
            return;
        }
    }
    const uint32_t pieces_code = (sflags & SERVER_PIECES_MASK) >> SERVER_PIECES_SHIFT;
    const uint8_t pieces = pieces_code == 3u ? purr_read_u8(r) : (uint8_t)pieces_code;
    if (r->failed) return;
    c->servers_read++;
    const uint32_t input_ack = server_tick + (uint32_t)early;
    if (their_time != c->their_time || !c->echo_valid) {
        c->their_time = their_time;
        c->echo_valid = (sflags & SERVER_ECHO_OK) != 0 && their_time != 0;
        c->echo_has_input_base = c->echo_valid && (sflags & SERVER_HAS_INPUT_BASE) != 0 && input_ack > 0;
        c->echo_tick = server_tick;
        c->echo_input_ack = input_ack;
        c->echo_at = c->now;
    }
    measure(c, echo, held);
    if (echo && c->got_number && c->got_sent_number == c->got_number
        && (int16_t)(uint16_t)(echo - c->got_sent_said) >= 0) c->got_acked = c->got_number;
    if (echo && c->download_sent_whole
        && (int16_t)(uint16_t)(echo - c->download_sent_said) >= 0) c->download_acked = c->download_sent_whole;
    if (server_tick >= c->heard_tick) { // The newest it said, as datagrams come in any order
        c->heard_tick = server_tick;
        c->heard_update = c->updates;
        c->heard_timed = echo != 0;
        c->heard_owes = c->mirror ? 0u : owes < OWED_TICKS_MOST ? owes : OWED_TICKS_MOST; // (Its own player's clock stopped with it)
        if (echo) c->heard_trip_ms = millis_since(c->now, echo);
    }
    if (upload_number && upload_number == c->upload_number) {
        if (upload_state == UPLOAD_PART) {
            if (upload_ack > c->upload_ack) c->upload_ack = upload_ack < c->upload_chunks ? upload_ack : c->upload_chunks;
            if (upload_ack == c->upload_ack) c->upload_mask = upload_mask;
        } else { // Whole: its pending command waits for a verified world now, like any other
            for (uint32_t i = 0; i < c->commands.count; i++) {
                pending_command *cmd = &c->commands.items[i];
                if (cmd->channel != c->upload_channel || cmd->sequence != c->upload_sequence) continue;
                cmd->uploaded = true;
                cmd->published = upload_published;
                if (upload_published) note_download(c, upload_published, cmd->data, cmd->size);
            }
            if (upload_published) stop_upload_client(c);
        }
    }
    // The newest it said, as datagrams come in any order. An older one still
    // counts for the least, if it's about the clock as it is (keep_early).
    const bool known = waited != WAIT_UNKNOWN;
    const int32_t wait = waited < -WAIT_MOST ? -WAIT_MOST : waited > WAIT_MOST ? WAIT_MOST : waited;
    if (!c->waited_known || server_tick >= c->waited_tick) {
        c->waited = known ? wait : 0;
        c->waited_known = known;
        c->waited_tick = server_tick;
    }
    if (known) note_early(c, server_tick, wait);
    if (input_ack > c->input_ack) c->input_ack = input_ack;
    if (!c->loaded) return;
    for (uint32_t i = 0; i < pieces; i++) {
        // Ticks back from the server's and whether it's without what came early, its frame's size, and which piece of
        // it, when there are more
        const uint32_t code = purr_read_varint(r), back = code >> 1u;
        const uint32_t total = purr_read_varint(r);
        const uint32_t count = (total + c->part - 1u) / c->part;
        // No frame is bigger than what the game's inputs can make (frame_capacity)
        const uint32_t most = c->game->client_state ? FRAME_MOST : frame_capacity(c->game);
        // (Half its hash and which parts it has, at the least)
        if (r->failed || total <= 8u - FRAME_HASH_KEPT || total > most - FRAME_HASH_KEPT) return; // Where the next piece starts is lost
        const uint32_t index = count > 1 ? purr_read_varint(r) : 0u;
        if (index >= count) return;
        const uint32_t from = index * c->part;
        const uint32_t size = total - from < c->part ? total - from : c->part;
        const uint8_t *bytes = purr_read_bytes(r, size);
        if (!bytes) return;
        const uint32_t tick = server_tick - back;
        if (back == 0 || back > server_tick || tick < c->verified || tick - c->verified >= c->w.history) continue;
        pending_frame *f = &c->frames[tick % c->w.history];
        if (code & 1u) {
            if (count == 1) early_brief_came(f, tick, bytes, size);
            continue;
        }
        if (f->tick != tick || !f->data) {
            drop_frame(f);
            *f = (pending_frame){.tick = tick, .size = FRAME_HASH_KEPT + total, .pieces = count,
                                 .data = calloc((size_t)FRAME_HASH_KEPT + total + count, 1)}; // (Zeros where the lower half was)
            if (!f->data) continue;
        }
        if (f->size != FRAME_HASH_KEPT + total || f->data[f->size + index]) continue;
        memcpy(f->data + FRAME_HASH_KEPT + from, bytes, size);
        f->data[f->size + index] = 1;
        f->had++;
    }
    early_hear(c, r, server_tick);
}

// A chunk of a big command on its way down (see DOWNLOAD): kept by its
// number until the tick that names it is run. The server sends one at a
// time, so one that doesn't fit takes the oldest whole one's place.
static void on_download(purr_client *c, purr_reader *r)
{
    const uint32_t number = purr_read_varint(r);
    const uint32_t size = purr_read_varint(r);
    const uint32_t index = purr_read_varint(r);
    const uint16_t bytes = purr_read_u16(r);
    const uint8_t *data = purr_read_bytes(r, bytes);
    if (r->failed || !data || !number || !c->loaded || !big_command(size) || size > (takes_messages(c->game) ? PURR_SHARD_MESSAGE_LIMIT : PURR_COMMAND_LIMIT)) return;
    const uint32_t part = c->part;
    const uint32_t chunks = chunks_of(size, part);
    if (index >= chunks || bytes != (size - index * part < part ? size - index * part : part)) return;
    download *d = download_by_number(c, number);
    if (!d) {
        if (number <= c->download_done) return; // Had, and run
        d = download_slot(c);
        if (!d) return;
        *d = (download){number, size, chunks, 0, malloc(size), calloc(chunks, 1)};
        if (!d->data || !d->have) {
            free_download(d);
            return;
        }
    }
    // (One it has whole has no list of chunks where it is this machine's own command, noted with its number)
    if (d->size != size || download_whole(d) || d->have[index]) return;
    memcpy(d->data + (size_t)index * part, data, bytes);
    d->have[index] = 1;
    d->had++;
    c->world_bytes += bytes;
}

// The record write_handover made, of a game of `players`: false where it isn't one. Its code is "" for a match with no
// room. Free it either way.
static bool read_handover(const uint8_t *bytes, const uint32_t size, const uint32_t players, handover *h)
{
    *h = (handover){0};
    purr_reader record = {bytes, size, 0, false};
    h->own = purr_read_varint(&record);
    h->open = purr_read_u8(&record) != 0;
    const uint8_t *code = purr_read_bytes(&record, PURR_ROOM_CODE_LENGTH);
    const uint8_t key = purr_read_u8(&record);
    const uint8_t *key_bytes = key <= PURR_ROOM_KEY_LENGTH ? purr_read_bytes(&record, key) : NULL;
    h->in_match = read_players(&record);
    h->digests = purr_alloc_zeroed(players, sizeof *h->digests);
    if (record.failed || !code || !key_bytes || h->own > players) return false;
    for (uint32_t i = 0; i < PURR_PLAYER_SET_BITS; i++) {
        if (!purr_players_has(&h->in_match, i)) continue;
        if (i >= players) return false; // No player the game takes
        h->digests[i] = purr_read_u64(&record);
    }
    h->banned = read_players(&record);
    if (purr_players_any(&h->banned)) h->ban_messages = purr_alloc_zeroed(players, sizeof *h->ban_messages);
    for (uint32_t i = 0; i < PURR_PLAYER_SET_BITS; i++) {
        if (!purr_players_has(&h->banned, i)) continue;
        if (i >= players) return false;
        h->digests[i] = purr_read_u64(&record);
        const uint8_t n = purr_read_u8(&record);
        const uint8_t *message = purr_read_bytes(&record, n);
        if (record.failed || !message || !h->digests[i]) return false;
        copy_message(h->ban_messages[i], (const char *)message, n);
    }
    const purr_player_set away = read_players(&record);
    for (uint32_t i = 0; i < PURR_PLAYER_SET_BITS; i++) {
        if (!purr_players_has(&away, i)) continue;
        if (i >= players || h->digests[i]) return false;
        h->digests[i] = purr_read_u64(&record);
        if (!h->digests[i]) return false;
    }
    const uint32_t changes = purr_read_varint(&record);
    if (record.failed || changes > changes_most(players)) return false;
    h->changes = purr_alloc_zeroed(changes + 1u, sizeof *h->changes);
    for (uint32_t i = 0; i < changes; i++) {
        change c = {.kind = purr_read_u8(&record)};
        c.player = purr_read_varint(&record);
        c.tick = purr_read_u32(&record);
        if (record.failed || c.player >= players || (c.kind != EVENT_JOIN && c.kind != EVENT_JOIN_REPLACING && c.kind != EVENT_LEAVE)) return false;
        h->changes[h->change_count++] = c;
    }
    if (!record.failed && record.at < record.size) {
        const uint8_t *salt = purr_read_bytes(&record, 32);
        if (!salt) return false;
        memcpy(h->account_salt, salt, 32);
        const purr_player_set bound = read_players(&record);
        h->identities = purr_alloc_zeroed(players, sizeof *h->identities);
        for (uint32_t i = 0; i < PURR_PLAYER_SET_BITS; i++) {
            if (!purr_players_has(&bound, i)) continue;
            if (i >= players) return false;
            const uint8_t *tag = purr_read_bytes(&record, 32);
            if (!tag || !h->digests[i]) return false;
            memcpy(h->identities[i], tag, 32);
        }
    }
    if (record.failed || record.at != record.size) return false;
    // A room's code and key are letters and digits, as the platform layer makes them
    for (uint32_t i = 0; code[0] && i < PURR_ROOM_CODE_LENGTH; i++) {
        if (!strchr(PURR_ROOM_CODE_LETTERS, code[i]) || !code[i]) return false;
        h->code[i] = (char)code[i];
    }
    for (uint32_t i = 0; i < key; i++) {
        const char k = (char)key_bytes[i];
        if (!((k >= '0' && k <= '9') || (k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z'))) return false;
        h->key[i] = k;
    }
    return true;
}

// A part of a handover record (see send_handover). Parts of a newer record
// than the one being put together start it over; once every part came, the
// record is read, and kept if it's sound.
static void on_handover(purr_client *c, purr_reader *r)
{
    if (c->game->client_state) return;
    const uint32_t version = purr_read_u32(r);
    const uint32_t size = purr_read_varint(r);
    const uint32_t part = purr_read_varint(r);
    if (r->failed || version <= c->handover.version || version < c->handover_version) return;
    if (size == 0 || size > handover_capacity(c->players)) return;
    const uint32_t parts = (size + c->part - 1u) / c->part;
    if (part >= parts) return;
    const uint32_t from = part * c->part;
    const uint32_t part_size = size - from < c->part ? size - from : c->part;
    const uint8_t *bytes = purr_read_bytes(r, part_size);
    if (!bytes) return;
    if (version != c->handover_version || size != c->handover_size || !c->handover_bytes) {
        free(c->handover_bytes);
        c->handover_bytes = calloc((size_t)size + parts, 1);
        c->handover_version = c->handover_bytes ? version : 0u;
        c->handover_size = size;
        if (!c->handover_bytes) return;
    }
    memcpy(c->handover_bytes + from, bytes, part_size);
    c->handover_bytes[size + part] = 1;
    for (uint32_t p = 0; p < parts; p++) {
        if (!c->handover_bytes[size + p]) return;
    }
    // Whole: the record. Done with the parts, whatever they made: one that isn't sound waits for the next version
    handover h;
    const bool sound = read_handover(c->handover_bytes, size, c->players, &h) && h.code[0];
    free(c->handover_bytes);
    c->handover_bytes = NULL;
    if (!sound) {
        free_handover(&h);
        return;
    }
    h.version = version;
    free_handover(&c->handover);
    c->handover = h;
}

static void client_receive(purr_client *c)
{
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    uint32_t size;
    const purr_transport *t = &c->desc.transport;
    while (t->receive && (size = t->receive(t->self, &from, data, sizeof data)) > 0) {
        if (from.kind != PURR_ADDRESS_LOOPBACK) c->traffic.received += size;
        if (!purr_address_equal(from, c->desc.server)) continue;
        c->arrived = arrived_of(t, c->now);
        purr_reader r = {data, size, 0, false};
        uint8_t says;
        uint8_t type = read_header(&r, &says);
        // A refusal is read in any protocol (FIXED_*): another build's server says why it won't take this one
        const bool other_protocol = !type && size >= FIXED_REFUSE && data[3] == MSG_REFUSE
            && purr_read_u16(&(purr_reader){data, size, 0, false}) == MAGIC;
        if (other_protocol) {
            type = MSG_REFUSE;
            r = (purr_reader){data, size, 4, false};
        }
        if (type == MSG_CHUNK || type == MSG_SPARE || type == MSG_DOWNLOAD || type == MSG_SERVER || type == MSG_HANDOVER
            || type == MSG_PACKET || type == MSG_SHARE || type == MSG_BYE) {
            const uint64_t tag = purr_read_u64(&r);
            const uint64_t expected = c->welcomed ? c->cookie : c->desc.cookie;
            if (r.failed || tag != session_tag(expected, c->nonce) || (!c->welcomed && type != MSG_BYE)) continue;
        }
        switch (type) {
        case MSG_WELCOME:
            if (!on_welcome(c, &r)) continue;
            take_early_chunks(c);
            break;
        case MSG_CHUNK: on_chunk(c, &r); break;
        case MSG_SPARE: on_spare(c, &r); break;
        case MSG_DOWNLOAD: on_download(c, &r); break;
        case MSG_SERVER:
            c->far_reliable = (says & HEADER_RELIABLE_BIT) != 0;
            on_server(c, &r);
            // A SERVER isn't answered for being heard: what it changed is (send_client), as ticks it brought
            c->last_heard = c->now;
            if (c->state == PURR_SESSION_OFFLINE) return;
            continue;
        case MSG_HANDOVER: on_handover(c, &r); break;
        case MSG_PACKET: {
            const purr_player_id sender = {purr_read_varint(&r)};
            const uint32_t packet = purr_read_u32(&r);
            if (r.failed || !sender.id || sender.id > c->players || !c->loaded || c->state != PURR_SESSION_CONNECTED) break;
            take_packet(c, sender, packet, r.data + r.at, r.size - r.at);
            break;
        }
        case MSG_SHARE:
            if (c->sharing) on_share(share_of(&c->share, c->nonce), &r, PURR_SHARE_BYTES);
            break;
        case MSG_REFUSE: {
            const uint32_t nonce = purr_read_u32(&r);
            const uint8_t why = purr_read_u8(&r);
            // Another game's: what the host's simulation is made of follows, which the sentence names the part of
            if (r.failed || nonce != c->nonce || c->welcomed || why < REFUSE_OTHER_GAME || why > REFUSE_DENIED
                || (other_protocol && why != REFUSE_OTHER_GAME) || (why != REFUSE_OTHER_GAME && r.at != r.size)) continue;
            const purr_disconnect_reason gone = why == REFUSE_OTHER_GAME ? PURR_DISCONNECT_WRONG_BUILD
                                              : why == REFUSE_FULL ? PURR_DISCONNECT_FULL
                                              : why == REFUSE_CLOSED ? PURR_DISCONNECT_CLOSED : PURR_DISCONNECT_DENIED;
            if (why == REFUSE_OTHER_GAME) {
                purr_simulation_difference(c->game, data + r.at, r.size - r.at, c->message);
                // Two builds from the same sources that still differ: most often an older one still running there
                char where[PURR_MESSAGE_BYTES];
                if (c->server_name[0] && strstr(c->message, "Build both from the same sources")) {
                    snprintf(where, sizeof where, "%s It was the host at %s: if that should be this build, close an "
                             "older copy of the game still running there.", c->message, c->server_name);
                    if (strlen(where) < PURR_MESSAGE_BYTES - 1u) copy_message(c->message, where, PURR_MESSAGE_BYTES - 1u);
                }
            } else copy_message(c->message, purr_disconnect_sentence(gone), PURR_MESSAGE_BYTES - 1u);
            go_offline(c, gone);
            break;
        }
        case MSG_WAIT: // It's there, and finding out who this player is: last_heard says so
            if (purr_read_u32(&r) != c->nonce || r.failed || r.at != r.size || c->welcomed) continue;
            break;
        case MSG_BYE: {
            const uint8_t why = purr_read_u8(&r);
            if (r.failed || why > BYE_BANNED) continue;
            if (why == BYE_KICKED || why == BYE_BANNED) {
                const uint8_t n = purr_read_u8(&r);
                const uint8_t *bytes = purr_read_bytes(&r, n);
                if (r.failed || r.at != r.size) continue;
                if (c->state != PURR_SESSION_OFFLINE) copy_message(c->message, (const char *)bytes, n);
                go_offline(c, why == BYE_BANNED ? PURR_DISCONNECT_BANNED : PURR_DISCONNECT_KICKED);
                break;
            }
            if (r.at != r.size) continue;
            if (why == BYE_HANDOVER) c->handed_over = c->state != PURR_SESSION_OFFLINE;
            go_offline(c, why == BYE_ENDED ? PURR_DISCONNECT_ENDED : PURR_DISCONNECT_SERVER_LEFT);
            break;
        }
        default: continue;
        }
        c->last_heard = c->now;
        c->heard_since_sent = true;
        if (c->state == PURR_SESSION_OFFLINE) return;
    }
}

// The downloads a frame's commands name (see dispatch_commands): read once
// its pieces are all there, by the same steps apply_frame_to takes
static void read_frame_names(const purr_client *c, pending_frame *f)
{
    f->read = true;
    f->name_count = 0;
    purr_reader r = {f->data, f->size, 0, false};
    purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    const uint32_t events = parts & FRAME_EVENTS ? purr_read_varint(&r) : 0u;
    skip_events(&r, events);
    const purr_player_set none = {0};
    const purr_player_set mask = parts & FRAME_INPUTS ? read_players(&r) : none;
    if (parts & FRAME_LATE) read_players(&r);
    if (parts & FRAME_INPUTS) {
        if (packed_frame_inputs(c->game)) {
            if (parts & FRAME_AFTER_INPUTS) purr_read_bytes(&r, purr_read_varint(&r));
            else r.at = r.size;
        } else {
            for (uint32_t slot = 0; slot <= c->players; slot++) {
                if (purr_players_has(&mask, slot)) purr_read_bytes(&r, purr_read_varint(&r));
            }
        }
    }
    const uint32_t count = parts & FRAME_COMMANDS ? purr_read_varint(&r) : 0u;
    for (uint32_t i = 0; i < count && i < PURR_COMMANDS_PER_TICK && !r.failed; i++) {
        purr_read_varint(&r);
        purr_read_varint(&r);
        const uint32_t size = purr_read_varint(&r);
        if (!size && c->game->command_runs) {
            purr_read_varint(&r); // Its channel
            continue;
        }
        if (!big_command(size)) {
            purr_read_bytes(&r, size);
            continue;
        }
        f->names[f->name_count++] = purr_read_varint(&r);
    }
    const uint32_t shard_count = parts & FRAME_SHARD ? purr_read_varint(&r) : 0u;
    if (shard_count > messages_per_tick(c->game)) {
        f->invalid = true;
        return;
    }
    for (uint32_t i = 0, named = 0; i < shard_count && !r.failed; i++) {
        const uint32_t size = purr_read_varint(&r);
        uint32_t number;
        (void)read_message(&r, size, &number);
        if (!number) continue;
        if (named++ == SHARD_DOWNLOADS_PER_TICK) {
            f->invalid = true;
            return;
        }
        f->names[f->name_count++] = number;
    }
    if (parts & FRAME_DESTROYED) {
        const uint32_t count_destroyed = purr_read_varint(&r);
        if (r.failed || count_destroyed > (r.size - r.at) / 2u
            || (uint64_t)count_destroyed * sizeof(purr_entity) > SIZE_MAX) return;
        f->destroyed = count_destroyed ? malloc((size_t)count_destroyed * sizeof *f->destroyed) : NULL;
        if (count_destroyed && !f->destroyed) return;
        for (uint32_t i = 0; i < count_destroyed; i++) {
            f->destroyed[i].birth = purr_read_varint64(&r);
            f->destroyed[i].lineage = purr_read_varint64(&r);
        }
        if (!r.failed) f->destroyed_count = count_destroyed;
    }
    if (parts & FRAME_LOCAL_EVENTS) {
        const uint32_t whole = purr_read_varint(&r);
        if (!whole) {
            f->events_digested = true;
            f->events_digest = purr_read_u32(&r);
        } else {
            const uint8_t *bytes = purr_read_bytes(&r, whole >> 1u);
            if (!bytes || !read_journal(c->game, bytes, whole >> 1u, f->tick, &f->events)) {
                f->invalid = true;
                return;
            }
            f->events_apart = (whole & 1u) != 0u;
            free(f->destroyed);
            f->destroyed = journal_destroyed(&f->events, &f->destroyed_count);
        }
    }
    if (r.failed || r.at != r.size) f->invalid = true;
}

// A frame is complete once every piece of it came, and every download its
// commands name is whole
static bool frame_complete(purr_client *c, pending_frame *f, const uint32_t tick)
{
    if (f->tick != tick || !f->data || f->had != f->pieces) return false;
    if (!f->read) read_frame_names(c, f);
    if (f->invalid) { drop_frame(f); return false; }
    for (uint32_t i = 0; i < f->name_count; i++) {
        const download *d = download_by_number(c, f->names[i]);
        if (!d || !download_whole(d)) return false;
    }
    return true;
}

static const uint8_t *own_input(const purr_client *c, const uint32_t tick, uint32_t *size)
{
    const uint32_t slot = tick % c->w.inputs;
    if (c->input_tick[slot] != tick) return NULL;
    *size = c->input_size[slot];
    return c->inputs + (size_t)slot * c->game->max_input_bytes;
}

// Whether a slot's input decoded from a frame matches this machine's own sample for the tick: directly, or once
// sanitized where the server told what Sanitize made of it instead of the raw sample. `theirs` and `scratch` may change.
static bool same_predicted_input(const purr_game *g, uint8_t *theirs, const uint8_t *own, uint8_t *scratch)
{
    if (memcmp(theirs, own, g->input_size) == 0) return true;
    if (!g->sanitize_input) return false;
    g->sanitize_input(theirs);
    memcpy(scratch, own, g->input_size);
    g->sanitize_input(scratch);
    return memcmp(theirs, scratch, g->input_size) == 0;
}

// Whether a tick went as it was predicted: no one joined or left, no one
// else's input is another than it was predicted with, and this machine's
// arrived in time, as it was sent (and the server's, when that's this
// machine's too). A tick it sampled no input for was predicted with the one
// before kept, which is what the server ran it with: that it says the tick had
// no input of this machine's is as predicted. So was one without another's:
// theirs stays, unless what came of it early was something else. And so was one
// with another's that only differs in what no code of the match reads, which
// the predicted ticks are given here (purr_game.give_unread).
static bool as_predicted(purr_client *c, const pending_frame *f)
{
    if (f->edits_size) return false;
    purr_reader r = {f->data, f->size, 0, false};
    purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    // What a guess can't have. (What was destroyed says who hears of it, not how the tick goes: a guess that stands
    // destroyed the same, or its hash says it didn't.)
    if (parts & (FRAME_EVENTS | FRAME_COMMANDS | FRAME_SHARD)) return false;
    const purr_player_set none = {0};
    const purr_player_set mask = parts & FRAME_INPUTS ? read_players(&r) : none;
    const purr_player_set late = parts & FRAME_LATE ? read_players(&r) : none;
    if (!c->game->set_input) return !purr_players_any(&mask);
    purr_player_set mine = none;
    purr_players_add(&mine, (uint32_t)c->player);
    if (c->server_input_mine) purr_players_add(&mine, c->players);
    const purr_game *g = c->game;
    const early_tick *early = early_at(c, f->tick);
    const bool gives = g->give_unread && g->world_input;
    const bool knows = gives || (early && early->count); // Something of the others' inputs, but that they stay
    if (!knows && players_beyond(&mask, &mine)) return false;
    uint32_t own_size = 0;
    const uint8_t *own = own_input(c, f->tick, &own_size);
    if (!own && (players_meet(&mask, &mine) || !knows)) return !purr_players_any(&mask);
    if (own && players_meet(&late, &mine)) return false; // The one it sampled came too late
    // A held input has no bytes in this frame. Without a world reader
    // there is no evidence it matches the prediction and no server hash
    // to catch a bad guess, so run the tick from its verified base.
    if (own && c->consensus && !g->world_input && !purr_players_has(&mask, (uint32_t)c->player)) return false;
    const bool packed_bits = packed_frame_inputs(g);
    const bool deltas = g->read_input_delta && g->world_input;
    uint8_t *base = c->scratch;
    uint8_t *theirs = c->scratch + g->input_size;
    if (own && g->world_input && !g->read_input(own, own_size, c->input)) return false;
    purr_bits ib = {0};
    uint32_t ib_size = 0;
    if ((parts & FRAME_INPUTS) && packed_bits) {
        ib_size = (parts & FRAME_AFTER_INPUTS) ? purr_read_varint(&r) : r.size - r.at;
        const uint8_t *ib_data = purr_read_bytes(&r, ib_size);
        if (!ib_data) return false;
        ib = (purr_bits){(uint8_t *)ib_data, ib_size, 0, false};
    }
    for (uint32_t slot = 0; slot <= c->players; slot++) {
        // Another's: as it came early, or not at all
        const bool others = !purr_players_has(&mine, slot);
        const early_input *in = others ? early_of(c, early, slot) : NULL;
        const uint32_t run = in ? c->early->run : 0u;
        const bool used = in && in->used[run], guessed = others && !used;
        if (others && (purr_players_has(&mask, slot) ? guessed && !gives : in && (in->other[run] || (used && !in->same[run])))) return false;
        if (!purr_players_has(&mask, slot)) {
            if (guessed && in && gives) { // One that came for a tick that hasn't it left something of it there
                g->world_input(world_at(c, f->tick), slot, theirs);
                give_unread(c, f->tick, slot, theirs);
            }
            if (others || !own) continue;
            // None means the tick had what the world was left with, which our sample
            // may not come to: the server can have rejected an old view timestamp, and
            // the game's Sanitize makes its own of a sample. So what the prediction had
            // is asked of its world, but where that's not kept: then the tick runs
            // again anyway, and only how often guesses fail goes by this.
            if (g->world_input) {
                g->world_input(world_at(c, f->tick), slot, theirs);
                clear_movement(g, theirs);
                const bool kept = world_kept(c, f->tick + 1u);
                if (kept) g->world_input(world_at(c, f->tick + 1u), slot, base);
                if (memcmp(theirs, kept ? base : c->input, g->input_size) != 0) return false;
            }
            continue;
        }
        if (guessed) {
            const uint32_t size = packed_bits ? 0u : purr_read_varint(&r);
            const uint8_t *bytes = packed_bits ? NULL : purr_read_bytes(&r, size);
            g->world_input(world_at(c, f->tick), slot, base);
            if (packed_bits) g->read_input_delta_bits(&ib, base, theirs);
            else if (!bytes || !(deltas ? g->read_input_delta(bytes, size, base, theirs) : g->read_input(bytes, size, theirs))) return false;
            if (ib.overflow) return false;
            if (g->sanitize_input) g->sanitize_input(theirs);
            give_unread(c, f->tick, slot, theirs);
            const void *ran = early_ran_in(c, f->tick, slot);
            if (!ran) return false;
            g->world_input(ran, slot, base);
            if (memcmp(theirs, base, g->input_size) != 0) return false;
            continue;
        }
        const uint8_t *given = others ? early_bytes(c, in) : own;
        const uint32_t given_size = others ? in->size : own_size;
        const uint8_t *input = others ? c->early->input : c->input;
        if (others && !g->read_input(given, given_size, c->early->input)) return false;
        if (packed_bits) {
            g->world_input(world_at(c, f->tick), slot, base);
            g->read_input_delta_bits(&ib, base, theirs);
            if (ib.overflow || !same_predicted_input(g, theirs, input, base)) return false;
            continue;
        }
        const uint32_t size = purr_read_varint(&r);
        const uint8_t *bytes = purr_read_bytes(&r, size);
        if (!bytes) return false;
        if (!deltas) {
            if (size == given_size && memcmp(bytes, given, size) == 0) continue;
            if (!g->world_input || !g->sanitize_input || !g->read_input || !g->read_input(bytes, size, theirs)
                || !same_predicted_input(g, theirs, input, base)) return false;
            continue;
        }
        // As the server sent it: what differs from the slot's input before the tick
        g->world_input(world_at(c, f->tick), slot, base);
        if (!g->read_input_delta(bytes, size, base, theirs) || !same_predicted_input(g, theirs, input, base)) return false;
    }
    if ((parts & FRAME_INPUTS) && packed_bits && (ib.overflow || (ib.bit + 7u) / 8u != ib_size)) return false;
    return !r.failed;
}

static void *world_at(const purr_client *c, const uint32_t tick)
{
    return c->worlds[tick % c->ring];
}

static bool world_kept(const purr_client *c, const uint32_t tick)
{
    return !(tick >= c->skipped_from && tick < c->skipped_to);
}

// The first tick whose world its ring still has
static uint32_t first_kept(const purr_client *c)
{
    const uint32_t ring = c->ahead + 2u > c->ring ? c->ahead + 2u - c->ring : 0u;
    const uint32_t kept = ring > c->kept_from ? ring : c->kept_from;
    return kept > c->first_tick ? kept : c->first_tick;
}

// The hash a frame says the world has after its tick: its upper half, from a server (same_half).
static uint64_t frame_hash(const pending_frame *f)
{
    purr_reader r = {f->data, f->size, 0, false};
    return purr_read_u64(&r);
}

// The tick a client just confirmed, to its session's recorder: the record a server's journal has of it, made of the
// frame this machine was sent, which in a game that hides nothing is the server's own (purr_replay runs it again)
// With the whole hash, `hash`, which the server had too
static void client_journal(purr_client *c, const uint32_t tick, const pending_frame *f, const uint64_t hash)
{
    purr_writer w = {.grows = true};
    purr_write_u32(&w, tick);
    purr_write_u32(&w, f->size);
    purr_write_u64(&w, c->consensus ? frame_hash(f) : hash);
    purr_write_bytes(&w, f->data + 8, f->size - 8u);
    purr_write_u32(&w, f->name_count);
    for (uint32_t i = 0; i < f->name_count; i++) {
        const download *d = download_by_number(c, f->names[i]); // Whole, or its frame wasn't complete
        purr_write_u32(&w, f->names[i]);
        purr_write_u32(&w, d ? d->size : 0u);
        if (d) purr_write_bytes(&w, d->data, d->size);
    }
    if (w.overflow) purr_out_of_memory();
    c->journal(c->journal_user, tick, w.data, w.size, world_at(c, tick), world_at(c, tick + 1u));
    free(w.data);
}

// Whether the server ran a frame's tick without this machine's input, which
// came too late for it.
static bool own_late(const purr_client *c, const pending_frame *f)
{
    purr_reader r = {f->data, f->size, 0, false};
    purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    if (!(parts & FRAME_LATE)) return false;
    if (parts & FRAME_EVENTS) {
        const uint32_t events = purr_read_varint(&r);
        skip_events(&r, events); // Which, and whose
    }
    if (parts & FRAME_INPUTS) read_players(&r);
    const purr_player_set late = read_players(&r);
    return !r.failed && purr_players_has(&late, (uint32_t)c->player);
}

#include "session_presses.h"

static void forget_owed(purr_client *c, uint32_t from);

// The movement in the inputs of the ticks before `end` that the server ran without them, as they came too late: owed to
// the next one it samples (pack_sample), so a mouse turned that far turns the player that far, and so are the presses
// that were in no others. Each tick is asked once, as its frame is run or a world that has it is taken in its place,
// which has no movement of its own in it either. A player who left is owed nothing: what they did before is no part of
// what they do once they're back.
static void owe_late(purr_client *c, const uint32_t end)
{
    const purr_game *g = c->game;
    if ((!g->owe_input && !g->presses) || c->mirror) return;
    if (c->owed_until + c->w.history < end) { // No older one's frame is kept
        c->owed_until = end - c->w.history;
        press_untold(c, c->owed_until);
    }
    for (; c->owed_until < end; c->owed_until++) {
        const uint32_t tick = c->owed_until;
        const pending_frame *f = &c->frames[tick % c->w.history];
        uint32_t size = 0;
        const bool came = f->data && f->tick == tick && f->had == f->pieces && !f->invalid;
        if (came && (f->out || c->out_ahead)) {
            forget_owed(c, tick);
            continue;
        }
        const bool late = came && own_late(c, f);
        if (!came) press_untold(c, tick + 1u);
        if (!late && !(came && c->presses)) continue;
        const uint8_t *own = own_input(c, tick, &size);
        if (!own || !g->read_input(own, size, c->input)) continue;
        if (late && g->owe_input) {
            if (!c->owed) c->owed = purr_alloc_zeroed(1, g->input_size);
            g->owe_input(c->input, c->owed);
        }
        if (!g->presses || tick < c->presses_until) continue;
        c->presses_until = tick + 1u;
        press_closed(c, tick, late);
    }
}

// Nothing it moved before is this match's, or this build's: `from` is the first tick whose input can be owed
static void forget_owed(purr_client *c, const uint32_t from)
{
    free(c->owed);
    c->owed = NULL;
    c->owed_until = c->presses_until = from;
    presses_free(c);
}

// Room for one more snapshot. The ones in use keep their ticks; the others,
// and new ones, fill the rest.
static bool room_ahead(purr_client *c)
{
    // Preserve the confirmed presentation interval as well as the prediction window.
    const uint32_t shown = (uint32_t)c->verified_view;
    const uint32_t oldest = shown > c->first_tick ? shown - 1u : c->first_tick;
    if (c->ahead + 1u - oldest < c->ring) return true;
    const uint32_t most = worlds_most(c->w);
    if (c->ring >= most) return false;
    preserve_view_before_grow(c, oldest);
    const uint32_t ring = c->ring * 2u > most ? most : c->ring * 2u;
    void **worlds = calloc(ring, sizeof *worlds);
    bool *moved = calloc(c->ring, sizeof *moved);
    if (!worlds || !moved) {
        free(worlds);
        free(moved);
        return false;
    }
    for (uint32_t t = oldest; t <= c->ahead; t++) {
        worlds[t % ring] = c->worlds[t % c->ring];
        moved[t % c->ring] = true;
    }
    uint32_t spare = 0;
    for (uint32_t i = 0; i < ring; i++) {
        if (worlds[i]) continue;
        while (spare < c->ring && moved[spare]) spare++;
        worlds[i] = spare < c->ring ? c->worlds[spare++] : calloc(1, c->game->world_size);
        if (!worlds[i]) { // Out of memory: keep what there was
            for (uint32_t k = 0; k < ring; k++) {
                bool old = false;
                for (uint32_t j = 0; j < c->ring && !old; j++) old = worlds[k] == c->worlds[j];
                if (!old) free(worlds[k]);
            }
            free(worlds);
            free(moved);
            return false;
        }
    }
    free(moved);
    free(c->worlds);
    c->worlds = worlds;
    c->ring = ring;
    if (oldest > c->kept_from) c->kept_from = oldest; // The ones before it didn't come along
    return true;
}

// This machine's own player (`twin`, while the session updates its server),
// level with the server before it runs `tick`: so its world after the tick is
// the server's (mirror_tick). NULL when there's none, or it's behind, as it is
// until its first world came and while another build takes over: it takes the
// server's world whole then (mirror_play).
static purr_client *mirrored(const purr_server *s, const uint32_t tick)
{
    purr_client *c = s->twin;
    if (!c || c->mirror != s || c->game != s->game || !c->loaded || c->verified != tick || c->ahead != tick) return NULL;
    return c;
}

// Where the server records what `tick` sends, for its own player's local
// handlers: all of it, as they hear the whole match. NULL where nothing
// listens.
static purr_event_log *mirror_hearing(purr_server *s, const uint32_t tick)
{
    purr_client *c = mirrored(s, tick);
    return c && s->game->tick_events ? purr_hearing_begin(&c->hearing, tick) : NULL;
}

// Whether this machine has a player of its own whose local handlers hear what
// the server's ticks send (its host takes them: purr_session_events), level
// with the server or not (mirror_hearing). A dedicated server, or a shard, has
// none.
static bool heard_here(const purr_server *s)
{
    const purr_client *c = s->twin;
    return c && c->mirror == s && c->game == s->game && s->game->tick_events && c->desc.events && c->desc.events->taken;
}

static void skip_inputs(purr_client *c, uint32_t tick);

// After the server ran `tick`: its own player's world is the server's, shared
// page by page until either changes, and the tick is confirmed as it is run,
// so what it sent goes out as predicted and verified at once. Played on the
// server's machine, a match is ticked once, whoever else is in it.
static void mirror_tick(purr_server *s, const uint32_t tick, const bool heard)
{
    purr_client *c = mirrored(s, tick);
    if (!c) return;
    if (heard) {
        purr_hearing_end(&c->hearing, tick);
        purr_hearing_confirm(&c->hearing, tick);
    }
    if (!room_ahead(c)) return; // Behind: it takes the world whole (mirror_play)
    preserve_view_slot(c, tick + 1u);
    s->game->copy_world(world_at(c, tick + 1u), s->world);
    c->verified = c->ahead = tick + 1u;
    if (c->sampled < c->ahead) skip_inputs(c, c->ahead);
}

// Runs `tick` on `world`, the world before it. With local handlers that hear
// the match, and a host that takes what they hear, the tick records what it
// sent, and what of it the tick hadn't told them yet goes out (purr/events.h).
static void run_tick(purr_client *c, void *world, const uint32_t tick)
{
    const purr_game *g = c->game;
    purr_engine_of(g)->ticks_settle(); // As in server_tick
    c->ran++;
    const bool anew = anew_turned(c); // Not heard before it's in use
    purr_event_log *events = !g->tick_events ? NULL : anew ? anew_hearing(c, tick) : purr_hearing_begin(&c->hearing, tick);
    if (events && tick == c->prepared_tick) purr_event_log_add(events, &c->preparation_events);
    if (!events) {
        g->tick(world, c->desc.jobs);
        return;
    }
    if (g->client_state && g->tick_own_events) {
        // ...and what the server journals of it for this machine's player, as far as this world goes
        purr_event_log *own = anew ? anew_own(c, tick) : purr_hearing_own(&c->hearing, tick);
        g->tick_own_events(world, c->desc.jobs, purr_player_from_index(c->player), own, events);
        for (uint32_t at = 0; at < own->size;) {
            purr_heard *heard = (purr_heard *)(own->bytes + at);
            at += heard->size;
            heard->tick = tick;
        }
    } else {
        g->tick_events(world, c->desc.jobs, events);
    }
    if (!anew) purr_hearing_end(&c->hearing, tick);
}

// Whether this machine's handlers hear a tick the server confirmed as the server does: true once `f->events` is the
// server's journal of it for this player, which came with the frame or is what this machine's own run of the tick
// recorded, by its hash. False: they're other journals, and the server's comes with a repair.
static bool journal_known(purr_client *c, pending_frame *f)
{
    if (!c->desc.events || !c->desc.events->taken) return true; // Nobody listens
    purr_event_log *own = purr_hearing_owned(&c->hearing, f->tick);
    if (!f->events_digested) {
        // Whole: as its own runs make them for a while, their hashes will do
        if (!own || !f->events.size || !c->journals_whole) return true;
        if (own->size == f->events.size && memcmp(own->bytes, f->events.bytes, own->size) == 0) {
            if (++c->journals_alike >= c->journals_needed) c->journals_whole = false;
        } else if (!f->events_apart) c->journals_alike = 0;
        return true;
    }
    if (!own) return true; // Nobody listened as it ran, so nothing of it was kept to hear
    if (purr_events_digest(own) != f->events_digest) {
        c->journals_whole = true;
        c->journals_alike = 0;
        if (c->journals_needed < JOURNALS_ALIKE_MOST) c->journals_needed *= 2u;
        return false;
    }
    const purr_event_log took = f->events;
    f->events = *own;
    *own = took;
    f->destroyed = journal_destroyed(&f->events, &f->destroyed_count);
    return true;
}

static void consensus_retain(purr_client *c, uint32_t boundary, uint64_t hash);
static uint64_t consensus_hash(const purr_client *c, uint64_t actual);
static bool consensus_changes(const purr_client *c);
static void consensus_apply_edits(purr_client *c, void *world, const pending_frame *f, bool record);

static inline bool check_endpoint(purr_client *c, const pending_frame *f, uint64_t expected, uint64_t actual)
{
    if (c->consensus) {
        actual = consensus_hash(c, actual);
        consensus_retain(c, f->tick + 1u, actual);
        c->out = f->out;
        // Only the local adapter receives this player list. Emit it on
        // application, never when the packet first enters the queue. Where one
        // player follows another in a seat, a list without either comes first.
        for (int i = f->stayed ? 0 : 1; f->roster && i < 2; i++) {
            uint8_t roster[17];
            purr_writer update = {roster, sizeof roster, 0, false, false};
            purr_write_u8(&update, 0x02);
            purr_write_u64(&update, i ? f->roster : f->stayed);
            purr_write_u64(&update, i ? f->rejoined : 0);
            send_packet(&c->desc.transport, c->desc.server, &update, &c->traffic);
        }
        // A closed frame has no server hash. Send the actual hash for
        // comparison, both for reused predictions and for corrected ticks.
        uint8_t bytes[13];
        purr_writer report = {bytes, sizeof bytes, 0, false, false};
        purr_write_u8(&report, 0x13);
        purr_write_u32(&report, f->tick);
        purr_write_u64(&report, actual);
        send_packet(&c->desc.transport, c->desc.server, &report, &c->traffic);
        return true;
    }
#if defined(PURR_TEST_CONSENSUS)
    if (f->report) {
        *f->report = actual;
        return true;
    }
#else
    (void)f;
#endif
    return same_half(actual, expected);
}

// A join or a leave that `tick` has, as it's confirmed: told once it is (purr_session_next_player)
static void note_came(purr_client *c, const uint32_t tick, const uint8_t kind, const uint32_t player)
{
    if (kind == EVENT_NUMBER) return;
    const uint32_t at = c->came_count++ % PURR_SESSION_CAME;
    c->came[at].tick = tick;
    c->came[at].player = player;
    c->came[at].joined = kind != EVENT_LEAVE;
}

// ...of a server's own tick, for its own player's client, which confirms it as it's run (mirror_tick)
static void mirror_came(purr_server *s, const uint32_t tick, const uint8_t kind, const uint32_t player)
{
    if (s->twin && s->twin->mirror == s) note_came(s->twin, tick, kind, player);
}

// Runs an authenticated frame on `world`: -1 for malformed data, 0 for a
// different endpoint hash, 1 for a match. Quiet repair comparisons need the
// valid mismatching endpoint without publishing what that speculative tick sent.
static int apply_frame_to(purr_client *c, void *world, const pending_frame *f, const bool record, uint64_t *computed)
{
    const purr_game *g = c->game;
    purr_reader r = {f->data, f->size, 0, false};
    const uint64_t hash = purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    const uint32_t events = parts & FRAME_EVENTS ? purr_read_varint(&r) : 0u;
    if (events > EVENTS_PER_PLAYER * c->players) return -1;
    for (uint32_t i = 0; i < events; i++) {
        uint32_t player, number;
        const uint8_t kind = read_event(&r, &player, &number);
        if (r.failed || player >= c->players || !apply_event(g, world, kind, player, number)) return -1;
        if (record) note_came(c, f->tick, kind, player);
    }
    const purr_player_set none = {0};
    const purr_player_set mask = parts & FRAME_INPUTS ? read_players(&r) : none;
    if (parts & FRAME_LATE) read_players(&r); // Late ones
    if (parts & FRAME_INPUTS) {
        if (packed_frame_inputs(g)) {
            const uint32_t ib_size = (parts & FRAME_AFTER_INPUTS) ? purr_read_varint(&r) : r.size - r.at;
            const uint8_t *ib_data = purr_read_bytes(&r, ib_size);
            if (!ib_data) return -1;
            purr_bits ib = {(uint8_t *)ib_data, ib_size, 0, false};
            for (uint32_t slot = 0; slot <= c->players; slot++) {
                if (!purr_players_has(&mask, slot)) continue;
                g->world_input(world, slot, c->scratch);
                g->read_input_delta_bits(&ib, c->scratch, c->input);
                if (ib.overflow) return -1;
                if (slot == c->players) g->set_server_input(world, c->input);
                else g->set_input(world, purr_player_from_index((int32_t)slot), c->input);
            }
            if (ib.overflow || (ib.bit + 7u) / 8u != ib_size) return -1;
        } else {
            for (uint32_t slot = 0; slot <= c->players; slot++) {
                if (!purr_players_has(&mask, slot)) continue;
                const uint32_t size = purr_read_varint(&r);
                const uint8_t *bytes = purr_read_bytes(&r, size);
                if (!bytes || !g->read_input) return -1;
                if (g->read_input_delta && g->world_input) { // What differs from the slot's input as the world keeps it
                    g->world_input(world, slot, c->scratch);
                    if (!g->read_input_delta(bytes, size, c->scratch, c->input)) return -1;
                } else if (!g->read_input(bytes, size, c->input)) {
                    return -1;
                }
                if (slot == c->players) g->set_server_input(world, c->input);
                else g->set_input(world, purr_player_from_index((int32_t)slot), c->input);
            }
        }
    }
    const uint32_t command_count = parts & FRAME_COMMANDS ? purr_read_varint(&r) : 0u;
    if (command_count > PURR_COMMANDS_PER_TICK || (command_count && (!g->command || !g->command_sequence))) return -1;
    for (uint32_t i = 0; i < command_count; i++) {
        const uint32_t player = purr_read_varint(&r);
        const uint32_t sequence = purr_read_varint(&r);
        const uint32_t size = purr_read_varint(&r);
        if (r.failed || player > c->players || size > PURR_COMMAND_LIMIT || (!size && !g->command_runs)) return -1;
        const purr_player_id sender = command_sender(player, c->players);
        if (!size) { // One of this player's own that the server alone ran (write_frame_commands)
            const uint32_t channel = purr_read_varint(&r);
            if (r.failed || (int32_t)player != c->player || !g->command(world, sender, channel, sequence, NULL, 0)) return -1;
            continue;
        }
        const uint8_t *data;
        if (big_command(size)) { // Its bytes came apart, as a download the frame names
            download *d = download_by_number(c, purr_read_varint(&r));
            if (!d || !download_whole(d) || d->size != size) return -1;
            data = d->data;
            if (record && d->number > c->download_done) c->download_done = d->number;
        } else {
            data = purr_read_bytes(&r, size);
        }
        uint32_t channel = 0;
        if (!data || !g->check_command(data, size, &channel)) return -1;
        // (A world that has only what this player sees has no other's sequences)
        if (channel != PURR_COMMAND_UNORDERED && player < c->players && (!g->client_state || (int32_t)player == c->player)) {
            const uint32_t previous = g->command_sequence(world, sender, channel);
            if (previous == UINT32_MAX || sequence != previous + 1u) return -1;
        }
        if (!g->command(world, sender, channel, sequence, data, size)) return -1;
    }
    // Shard messages, in the server's order, before the tick as the server applied them
    const uint32_t shard_count = parts & FRAME_SHARD ? purr_read_varint(&r) : 0u;
    if (shard_count > messages_per_tick(g) || (shard_count && !takes_messages(g))) return -1;
    for (uint32_t i = 0; i < shard_count; i++) {
        const uint32_t size = purr_read_varint(&r);
        if (r.failed || !size || size > PURR_SHARD_MESSAGE_LIMIT) return -1;
        uint32_t number;
        const uint8_t *data = read_message(&r, size, &number);
        if (number) {
            download *d = download_by_number(c, number);
            if (!d || !download_whole(d) || d->size != size) return -1;
            data = d->data;
            if (record && d->number > c->download_done) c->download_done = d->number;
        }
        if (!data) return -1;
        take_message(g, world, data, size);
    }
    if (parts & FRAME_DESTROYED) {
        const uint32_t count_destroyed = purr_read_varint(&r);
        if (r.failed || count_destroyed > (r.size - r.at) / 2u
            || (uint64_t)count_destroyed * sizeof(purr_entity) > SIZE_MAX) return -1;
        for (uint32_t i = 0; i < count_destroyed; i++) {
            purr_read_varint64(&r);
            purr_read_varint64(&r);
        }
    }
    if (parts & FRAME_LOCAL_EVENTS) {
        const uint32_t whole = purr_read_varint(&r);
        purr_read_bytes(&r, whole ? whole >> 1u : JOURNAL_DIGEST);
    }
    if (r.failed || r.at != r.size) return -1;
    if (record) {
        run_tick(c, world, f->tick);
        note_born(c, world, f->tick + 1u, 1u);
    } else {
        g->tick(world, c->desc.jobs);
    }
    if (f->edits_size) consensus_apply_edits(c, world, f, record);
    const uint64_t actual = g->client_hash ? g->client_hash(world, purr_player_from_index(c->player))
                                          : hash_of(g, world, c->desc.jobs);
    if (computed) *computed = actual;
    // Historical consensus ticks are hashed as usual but never reported.
    // The relay accepts reports only from players live at that boundary.
    if (c->consensus && !record) {
        return !f->has_report || hash == consensus_hash(c, actual);
    }
    return check_endpoint(c, f, hash, actual);
}

static void catch_up_room(purr_client *c);
static int64_t due_tick(const purr_client *c);

// Runs a tick whose frame came whole on `world`, a private one: nothing it sends is recorded or heard. Its hash isn't
// looked at: the world is to be compared, and is expected to be another than the server's.
typedef enum quiet_run { QUIET_RAN, QUIET_WAITS, QUIET_FAILED } quiet_run;
static quiet_run run_quietly(purr_client *c, void *world, const uint32_t tick)
{
    const purr_game *g = c->game;
    if (g->prepare_pending && g->prepare_pending(world)) return QUIET_FAILED;
    if (c->ran_now >= 4u || c->ran_now >= c->room.most) return QUIET_WAITS;
    pending_frame *frame = &c->frames[tick % c->w.history];
    if (frame->tick != tick || !frame->data || frame->had != frame->pieces) return QUIET_WAITS;
    if (!frame->read) read_frame_names(c, frame);
    if (frame->invalid) return QUIET_FAILED;
    for (uint32_t i = 0; i < frame->name_count; i++) {
        const download *d = download_by_number(c, frame->names[i]);
        if (!d || !download_whole(d)) return QUIET_WAITS;
    }
    // Stream-only frames contain no authoritative input/command data.
    if (frame->data[8] & FRAME_REPAIR) return QUIET_FAILED;
    if (c->desc.now_ns) {
        const uint64_t now = c->desc.now_ns();
        if (c->ran_now == 0u) c->began_now = now;
        else if (c->ran_now >= c->room.least && now - c->began_now >= c->room.time) return QUIET_WAITS;
    }
    purr_engine_of(g)->ticks_settle(); // As in server_tick
    if (apply_frame_to(c, world, frame, false, NULL) < 0) return QUIET_FAILED;
    c->ran++;
    c->ran_now++;
    return QUIET_RAN;
}

// Keeps this machine's own run up to `to`, as `world` is and as its hearing recorded the ticks, to ask for a repair
// against.
static void keep_own_run(purr_client *c, const void *world, const uint32_t to)
{
    const purr_game *g = c->game;
    own_run *own = &c->own;
    own->kept = false;
    if (!g->client_changes_sums || !g->client_changes_back || !g->client_hash || c->own_refused == c->verified + 1u
        || to <= c->verified || to - c->verified > OWN_TICKS) return;
    if (g->prepare_pending && g->prepare_pending(world)) return;
    if (!own->world) own->world = purr_alloc_zeroed(1, g->world_size);
    g->copy_world(own->world, world);
    own->kept = true;
    own->summed = false;
    own->from = c->verified;
    own->to = to;
    own->had = 0;
    own->said = -1.0;
    for (uint32_t i = 0; i < to - own->from; i++) {
        purr_event_log *journal = &own->journals[i];
        purr_event_log_clear(journal);
        const purr_event_log *ran = c->desc.events && c->desc.events->taken ? purr_hearing_owned(&c->hearing, own->from + i) : NULL;
        if (!ran) continue;
        own->had |= 1ull << i;
        for (uint32_t at = 0; at < ran->size;) {
            const purr_heard *heard = (const purr_heard *)(ran->bytes + at);
            at += heard->size;
            purr_event_log_copy(journal, ran, heard, heard->as);
        }
    }
}

// What a CLIENT says of its own run before the groups' sums (OWN_FOLLOWS): how many entities it has, the header, how
// many ticks and what each announced. The sums get what this leaves of the room there is (settle_own_run): counted
// apart from what's written, they could come out a byte too long to ever be said, and no repair would come
static uint32_t own_run_before_sums(const uint32_t ticks, const uint32_t jmask, const uint32_t jcount)
{
    return 2u + (ticks > 1u ? varint_size(ticks - 1u) : 0u) + (jmask ? varint_size(jmask) + JOURNAL_DIGEST * jcount : 0u);
}

// How far its own run goes, and what it came to, before it's first said. To the tick that came out otherwise, as a
// rule. Soon after another repair, more is likely wrong in the ticks since that one, which this machine can't know
// before their frames come, each then a repair of its own a round trip long: so it goes on to where the server will be
// as it hears this, as this machine predicts it, or by the frames it has where it predicts no whole world so far. The
// server says what of all that came out otherwise. `room`: the bytes there are to say it in.
// One that's catching up runs only a few ticks an update: a run ending far short of the server is repaired to where it
// ends, a round trip later, so each repair would leave it further behind until it's sent the whole world again. It asks
// for the server's world as it is by then instead (`repair_stream`).
static bool settle_own_run(purr_client *c, const uint32_t room)
{
    const purr_game *g = c->game;
    own_run *own = &c->own;
    if (c->repairs && c->now - c->repaired_at <= 1.0) {
        const double waits = c->waited_known && c->waited > 0 ? (double)c->waited * (double)c->tick_rate / WAITS : 0.0;
        const int64_t due = due_tick(c);
        const int64_t server = (due > (int64_t)c->ahead ? due : (int64_t)c->ahead) - (int64_t)waits - 1;
        uint32_t to = c->ahead > (uint32_t)waits + 1u ? c->ahead - (uint32_t)waits - 1u : 0u;
        if (to > own->from + OWN_TICKS) to = own->from + OWN_TICKS;
        if (g->predict_far && to > c->far_from) to = c->far_from; // From there on, what's far from its player stood still
        if (to > own->to && to <= c->ahead && world_kept(c, to)) keep_own_run(c, world_at(c, to), to);
        else {
            while (own->to - own->from < OWN_TICKS && run_quietly(c, own->world, own->to) == QUIET_RAN) own->to++;
        }
        if (!own->kept || (g->prepare_pending && g->prepare_pending(own->world))) return false;
        if (server > (int64_t)own->to + (int64_t)(c->tick_rate / 4u)) {
            c->repair_stream = true;
            return false;
        }
    }
    const uint32_t ticks = own->to - own->from;
    uint32_t jmask = 0, jcount = 0;
    for (uint32_t i = 0; i < ticks; i++) {
        if ((own->had >> i & 1u) && purr_events_digest(&own->journals[i])) {
            jmask |= 1u << i;
            jcount++;
        }
    }
    const uint32_t before = own_run_before_sums(ticks, jmask, jcount);
    own->sums.count = room > before ? (room - before) / 2u : 0u;
    own->summed = g->client_changes_sums(own->world, world_at(c, own->from), purr_player_from_index(c->player), &own->sums);
    return own->summed;
}

// Says of its own run what the repair it asks for is to be made against (OWN_NONE: nothing, it's to be made whole),
// and again once an answer should have come. The bytes it took.
static uint32_t say_own_run(purr_client *c, purr_writer *w, const uint32_t room)
{
    own_run *own = &c->own;
    const uint32_t at = w->size;
    const uint64_t have = c->loaded && c->game->client_rows ? c->game->client_rows(world_at(c, c->verified)) : 0u;
    uint8_t rows = 0;
    while (rows < ROWS_MOST && UINT64_C(1) << rows < have) rows++;
    purr_write_u8(w, rows);
    const bool streamed = c->repair_stream;
    if (own->kept && (own->from != c->verified || c->repair_stream || (!own->summed && !settle_own_run(c, room)))) own->kept = false;
    if (!own->kept) {
        // This CLIENT's flags are written: one that only now asks for the server's world as it is says so in its next,
        // and until then nothing the server would repair to an older tick by
        purr_write_u8(w, c->repair_stream && !streamed ? OWN_SAID : OWN_NONE);
        return w->size - at;
    }
    const uint32_t ticks = own->to - own->from;
    uint32_t digests[OWN_TICKS] = {0};
    uint32_t jmask = 0, jcount = 0;
    for (uint32_t i = 0; i < ticks; i++) {
        digests[i] = own->had >> i & 1u ? purr_events_digest(&own->journals[i]) : 0u;
        if (digests[i]) {
            jmask |= 1u << i;
            jcount++;
        }
    }
    uint32_t nz = 0;
    for (uint32_t i = 0; i < own->sums.count; i++) nz += own->sums.of[i] != 0u;
    const uint32_t mask_bytes = (own->sums.count + 7u) / 8u;
    const bool sparse = mask_bytes + 2u * nz < 2u * own->sums.count;
    const uint32_t sums_bytes = sparse ? mask_bytes + 2u * nz : 2u * own->sums.count;
    const uint32_t size = own_run_before_sums(ticks, jmask, jcount) + sums_bytes;
    if (size > room || (own->said >= 0.0 && (c->receiving || c->now - own->said < resend_after(c->rtt_ms, c->reliable)))) {
        purr_write_u8(w, OWN_SAID);
        return w->size - at;
    }
    own->said = c->now;
    uint8_t groups = 0;
    while (1u << groups < own->sums.count) groups++;
    const uint8_t head = (uint8_t)((2u + groups) | (jmask ? OWN_HAS_JOURNALS : 0u)
        | (sparse ? OWN_SPARSE_SUMS : 0u) | (ticks > 1u ? OWN_MULTI_TICK : 0u));
    purr_write_u8(w, head);
    if (ticks > 1u) purr_write_varint(w, ticks - 1u);
    if (jmask) {
        purr_write_varint(w, jmask);
        for (uint32_t i = 0; i < ticks; i++) if (digests[i]) purr_write_u32(w, digests[i]);
    }
    if (sparse) {
        uint8_t mask[PURR_CLIENT_GROUPS_MOST / 8u] = {0};
        for (uint32_t i = 0; i < own->sums.count; i++) if (own->sums.of[i]) mask[i >> 3] |= (uint8_t)(1u << (i & 7u));
        purr_write_bytes(w, mask, mask_bytes);
        for (uint32_t i = 0; i < own->sums.count; i++) if (own->sums.of[i]) purr_write_u16(w, own->sums.of[i]);
    } else {
        for (uint32_t i = 0; i < own->sums.count; i++) purr_write_u16(w, own->sums.of[i]);
    }
    return w->size - at;
}

// An unverified comparison endpoint used only to reduce a repair's bytes. Delay
// clients have no predicted endpoint at the offered tick; partial predictions
// deliberately hold excluded entities at older ticks. In both cases replay authenticated
// complete frames into a private world without recording or delivering events.
// A hash mismatch is expected here; malformed frames and preparation are not.
static bool copy_repair_candidate(purr_client *c, const uint32_t target)
{
    const purr_game *g = c->game;
    c->repair_candidate_waiting = false;
    if (!c->loaded || !g->client_state || target < c->verified
        || target - c->verified >= c->w.history) return false;
    // The receive path runs before play. Establish this moment's shared tick
    // allowance here; play's later call is idempotent at the same timestamp.
    catch_up_room(c);
    const void *world = NULL;
    if (target <= c->ahead && world_kept(c, target) && (!g->predict_far || target == c->verified)) world = world_at(c, target);
    else {
        if (!c->repair_candidate_world) {
            if (g->prepare_pending && g->prepare_pending(world_at(c, c->verified))) return false;
            c->repair_candidate_world = calloc(1, g->world_size);
            if (!c->repair_candidate_world) return false;
            g->copy_world(c->repair_candidate_world, world_at(c, c->verified));
            c->repair_candidate_tick = c->verified;
        }
        if (c->repair_candidate_tick < c->verified || c->repair_candidate_tick > target) {
            g->copy_world(c->repair_candidate_world, world_at(c, c->verified));
            c->repair_candidate_tick = c->verified;
        }
        while (c->repair_candidate_tick < target) {
            const quiet_run ran = run_quietly(c, c->repair_candidate_world, c->repair_candidate_tick);
            c->repair_candidate_waiting = ran == QUIET_WAITS;
            if (ran != QUIET_RAN) return false;
            c->repair_candidate_tick++;
        }
        world = c->repair_candidate_world;
    }
    if (g->prepare_pending && g->prepare_pending(world)) return false;
    uint32_t size = 0;
    uint8_t *bytes = g->client_state(world, purr_player_from_index(c->player), &size);
    if (!bytes) return false;
    free(c->repair_candidate);
    c->repair_candidate = bytes;
    c->repair_candidate_size = size;
    c->repair_candidate_target = target;
    return true;
}

// What a predicted tick cost, for the input delay to go by (adjust_delay): a
// moving mean of a tick's, and apart, of the first tick of a rollback, which
// finds or makes again what C keeps of the world at the tick it starts from
// (`rerun_first`). A tick that took many times its mean is the machine
// stalling, not the tick, and counts as COST_STALL ticks' worth: a tick that
// got dearer is still learned within a few. What a rollback's ticks cost is
// summed for the update (`resim_now`).
static void note_tick_cost(purr_client *c, double cost)
{
    if (c->rerunning && c->rerun_tick++ == 0u) {
        // Not in its first second with a world: everything is cold then, and it's catching up
        if (c->now - c->early_from >= COLD_SECONDS) c->rerun_firsts[c->rerun_count++ % REPLAY_SAMPLES] = cost;
        c->resim_now += cost;
        return;
    }
    if (c->tick_cost > 0.0 && cost > c->tick_cost * COST_STALL) cost = c->tick_cost * COST_STALL;
    c->tick_cost = c->tick_cost > 0.0 ? c->tick_cost * 0.9 + cost * 0.1 : cost;
    if (c->rerunning) c->resim_now += cost;
}

// What a rollback's first tick costs: the median of the last rollbacks', so
// one that the machine stalled in, or that found everything cold, says
// nothing by itself. 0 before any.
static double rerun_first_cost(const purr_client *c)
{
    const uint32_t count = c->rerun_count < REPLAY_SAMPLES ? c->rerun_count : REPLAY_SAMPLES;
    if (count == 0u) return 0.0;
    double sorted[REPLAY_SAMPLES];
    for (uint32_t i = 0; i < count; i++) { // Insertion sort: a handful
        const double v = c->rerun_firsts[i];
        uint32_t at = i;
        while (at > 0u && sorted[at - 1u] > v) {
            sorted[at] = sorted[at - 1u];
            at--;
        }
        sorted[at] = v;
    }
    return sorted[count / 2u];
}

// Whose input predicted tick `tick` doesn't guess: this machine's own, and that of players with nothing in it, which
// stays as it was
static purr_player_set unguessed(const purr_client *c, const uint32_t tick)
{
    purr_player_set known = {0};
    for (uint32_t i = 0; tick >= c->far_from && i * 64u < c->players; i++) {
        const uint32_t rest = c->players - i * 64u;
        const uint64_t all = rest < 64u ? (1ull << rest) - 1u : ~0ull;
        known.bits[i] = all & ~(i < c->near_players.words ? c->near_players.bits[i] : 0u);
        if (known.bits[i]) known.words = i + 1u;
    }
    purr_players_add(&known, (uint32_t)c->player);
    if (c->server_input_mine || c->consensus) purr_players_add(&known, c->players);
    return known;
}

// What the game's filters say of `world`, the confirmed one of `tick`, by what they said of the last one: once for each, as
// a no has to last. Only a client that predicts asks. One that catches up doesn't, and starts from the world it's level with
static void ask_filters(const purr_client *c, void *world, const uint32_t tick)
{
    const purr_game *g = c->game;
    if (!g->ask_filters || !c->predicts || c->player < 0 || c->catching_up) return;
    const double hold = FILTER_HOLD_SECONDS * (double)c->tick_rate;
    const purr_engine *const engine = purr_engine_of(g);
    const purr_jobs *const loops = engine->loops_enter(c->desc.jobs);
    g->ask_filters(world, tick > c->verified ? confirmed_world(c) : NULL, purr_player_from_index(c->player),
                   hold > 1.0 ? (uint32_t)hold : 1u, tick - c->verified);
    engine->loops_leave(loops);
}

static bool tag_predicted(const purr_client *c, void *world, uint32_t tick, purr_player_set *near)
{
    const purr_game *g = c->game;
    const purr_player_id me = purr_player_from_index(c->player);
    if (g->ask_filters) { // Of one that came whole, or was caught up with, they haven't said anything yet
        ask_filters(c, (void *)(uintptr_t)confirmed_world(c), c->verified);
        if (tick == c->verified) g->share_filters(world, confirmed_world(c));
    }
    if (tick > c->verified && g->predict_ahead) return g->predict_ahead(world, confirmed_world(c), me, near);
    return g->predict_far(world, me, near);
}

// Runs predicted tick `tick`: the snapshot after it is the one before it, run
// with this machine's input. With a clock, it measures what the tick cost,
// for the input delay to go by (adjust_delay).
//
// Everyone else's input is a guess: their last one, which the world before
// has. A guess `guess` ticks past the last tick the server confirmed has gone
// on long enough: from there the others are taken to have let go
// (purr_game.let_go_inputs), so what a player was doing is only carried that
// far past what's known, however far ahead this machine runs. The ticks after
// start from this one's world, where they've let go already. What came of
// their inputs early is no guess: those are used, and a guess counts from a
// player's last one.
static void run_predicted_in(purr_client *c, void *world, const uint32_t tick, const bool rewrite)
{
    const purr_game *g = c->game;
    if (tick == c->verified) arrivals_take(c, world, tick, true);
    // What's far from this machine's player isn't run: as the server last
    // confirmed it, from the verified world each run of predictions starts
    // from, which has none tagged. While nothing is far, each tick looks again.
    if (c->far_from < c->verified || c->far_from >= tick + 1u) {
        c->far_from = UINT32_MAX; // No tick before this one was
        c->far_carry = UINT32_MAX;
    }
    if (g->predict_far) {
        const bool need_tag = tick == c->verified || c->far_from == UINT32_MAX
            || (g->prediction == PURR_PREDICTION_OWNED && c->far_carry != tick);
        c->far_carry = UINT32_MAX;
        if (need_tag) {
            purr_player_set near = {0};
            const purr_engine *const engine = purr_engine_of(g);
            const purr_jobs *const loops = engine->loops_enter(c->desc.jobs);
            const bool tagged = tag_predicted(c, world, tick, &near);
            engine->loops_leave(loops);
            if (tagged && c->far_from == UINT32_MAX) {
                c->far_from = tick;
                c->far_since = c->verified;
                c->near_players = near;
            } else purr_players_union(&c->near_players, &near);
        }
    }
    if (c->peers) ghosts_before(c, world, tick);
    if (c->early) early_use(c, world, tick);
    bool changed = false;
    if (g->predict_inputs) {
        purr_player_set mine = unguessed(c, tick);
        if (c->early) early_known(c, tick, &mine);
        changed = g->predict_inputs(world, &mine);
        if (changed && c->input_guessed == UINT32_MAX) c->input_guessed = tick;
    }
    if (c->early) early_guessed(c, tick, changed, NULL);
    if (g->let_go_inputs && (c->let_go == UINT32_MAX || g->predict_inputs || c->early) && tick - c->verified >= c->guess) {
        purr_player_set mine = unguessed(c, tick);
        if (c->early) early_still_guessed(c, tick, &mine);
        if (g->let_go_inputs(world, &mine)) {
            if (c->let_go == UINT32_MAX) c->let_go = tick;
            if (c->early) early_guessed(c, tick, changed, &mine);
        }
    }
    uint32_t size = 0;
    const uint8_t *own = g->set_input && !c->out && !c->out_ahead ? own_input(c, tick, &size) : NULL;
    if (own && g->read_input(own, size, c->input)) {
        view_in_world(g, world, tick, c->input);
        const purr_player_id me = purr_player_from_index(c->player);
        g->set_input(world, me, c->input);
        if (c->server_input_mine) g->set_server_input(world, c->input);
    }
    const uint64_t started = c->desc.now_ns ? c->desc.now_ns() : 0u;
    c->ran_ahead++;
    run_tick(c, world, tick);
    note_born(c, world, tick + 1u, 1u);
    if (tick >= c->far_from && g->predict_born) {
        const bool placed = world == world_at(c, tick + 1u); // Not one that's yet to take that one's place
        const void *const prev = placed && world_kept(c, tick) ? world_at(c, tick) : NULL;
        if (g->predict_born(world, prev, purr_player_from_index(c->player), &c->near_players) && placed) c->far_carry = tick + 1u;
    }
    // A handover can replace a ghost or bring an entire tree, with old birth keys.
    if (arrivals_take(c, world, tick + 1u, false) && g->predict_far) {
        purr_player_set near = {0};
        if (tick >= c->far_from && g->shards->tag_arrivals)
            g->shards->tag_arrivals(world, world_at(c, tick), world_at(c, c->verified), purr_player_from_index(c->player), &near);
        else tag_predicted(c, world, tick + 1u, &near);
        purr_players_union(&c->near_players, &near);
    }
    arrivals_note(c, world, tick + 1u);
    if (rewrite) finish_view_rewrite(c, tick + 1u);
    if (c->desc.now_ns) note_tick_cost(c, (double)(c->desc.now_ns() - started) * 1e-9);
}

static void run_predicted(purr_client *c, const uint32_t tick)
{
    const purr_game *g = c->game;
    preserve_view_slot(c, tick + 1u);
    void *world = world_at(c, tick + 1u);
    g->copy_world(world, world_at(c, tick));
    run_predicted_in(c, world, tick, true);
}

// Seconds an update may spend running predicted ticks again
static double resim_budget(const purr_client *c)
{
    return c->desc.resim_budget > 0.0 ? c->desc.resim_budget : RESIM_BUDGET;
}

// How many ticks apart rollbacks should be by what one costs alone (rollback_pace)
static uint32_t rollback_afforded(const purr_client *c)
{
    if (!c->desc.now_ns) return 1u;
    const double lead = (double)(c->ahead - c->verified);
    const double span = c->lead_mean > lead ? c->lead_mean : lead;
    const double first = rerun_first_cost(c);
    const double one = (first > 0.0 ? first : c->tick_cost) + (span > 1.0 ? span - 1.0 : 0.0) * c->tick_cost;
    const double budget = resim_budget(c);
    if (one >= budget) return 3u;
    if (one >= budget * 0.5) return 2u;
    return 1u;
}

// How many ticks a predicting client leaves between rollbacks, whatever they're for: confirmed ticks that came out
// otherwise, others' inputs that came early, and guesses that let go (rollback_due). 1 (every tick) when rollbacks are
// light, rising to 2 (30 Hz at 60 Hz) where one rollback costs half the budget, and 3
// (20 Hz) where it costs all of it, while keeping 0 ms local input delay: what
// others do is shown late where a machine can't afford better, and only there. Discrete commands, events, and
// local late inputs flush immediately regardless of pace, and so does a repair, of which one comes a round trip at most.
// The first after a while without one waits for nothing.
// The same rule for every game: one that hides state, or predicts only what's near its player, waits as any other.
static uint32_t rollback_pace(const purr_client *c)
{
    if (!c->desc.now_ns || !c->predicts || c->catching_up) return 1u;
    return c->ahead <= c->verified + 2u ? 1u : rollback_afforded(c);
}

// Whether the last rollback is as long ago as this machine needs between two
static bool rollback_due(const purr_client *c)
{
    const uint32_t pace = rollback_pace(c);
    const double since = c->now - c->rolled_back_at;
    return pace <= 1u || since < 0.0 || !c->tick_rate || since >= ((double)pace - 0.1) / (double)c->tick_rate;
}

// A finish belongs to this snapshot. Do not disconnect or stop receiving
// frames on a prediction: the very next correction can undo it.
static bool finished_at(const purr_client *c, uint32_t tick)
{
    return c->game->uses_finish && c->game->ended(world_at(c, tick));
}

// The final world must be visible even when the presentation clock was behind.
// A server stops sending frames when the last scene unloads. The relay has
// no world, so clients also check that end condition after each closed tick.
static bool settled_finish(purr_client *c)
{
    if (!c->game->uses_finish && !(c->consensus && c->verified && c->game->ended)) return false;
    if (!c->game->ended(world_at(c, c->verified))) return false;
    c->ahead = c->verified;
    c->verified_view = (double)c->verified;
    c->stale_pending = c->catching_up = false;
    c->stale_ticks = 0u;
    return true;
}

// A part of a rollback is over, for a host's profile. All of one moment's are one rollback: the confirmed ticks that
// came out otherwise, and the predicted ones after them.
static void profile_rollback(purr_client *c, purr_profile *profile, const uint64_t began)
{
    purr_profile_rollback(profile, began, c->rolled_at != c->now);
    c->rolled_at = c->now;
}

// The ticks from `from` on are about to run again: what's known of how they ran goes, and is found again as they do
static void forget_from(purr_client *c, const uint32_t from)
{
    if (c->input_guessed < c->verified || c->input_guessed >= from) c->input_guessed = UINT32_MAX;
    if (c->far_from < c->verified || c->far_from >= from) c->far_from = c->far_carry = UINT32_MAX;
    // Where the others let go is found again, from the tick confirmed now
    if (c->let_go < c->verified || c->let_go >= from) c->let_go = UINT32_MAX;
    early_predicted(c, from);
}

static void predict_rest(purr_client *c, uint32_t from)
{
    if (!world_kept(c, from)) from = c->verified;
    if (from <= c->verified) {
        c->stale_pending = false;
        c->stale_ticks = 0u;
    }
    forget_from(c, from);
    // What the rollback costs is measured tick by tick for the input delay to
    // go by (note_tick_cost): its first tick apart from the rest
    c->rerunning = c->desc.now_ns != NULL;
    c->rerun_tick = 0u;
    if (from < c->ahead) c->rerun_at = c->rolled_back_at = c->now;
    // A host's profile counts them apart from the ticks run the first time (purr_profile.ticks_again)
    purr_profile *profile = c->desc.jobs ? c->desc.jobs->profile : NULL;
    const bool rolls = profile && from < c->ahead;
    const uint64_t rollback_began = rolls ? purr_time_now_ns() : 0u;
    if (profile) profile->again = true;
    // On a streak of mispredictions, intermediate predicted snapshots [from+1, keep_from) are never reused:
    // stepping them in place on one owned world (refs == 1) avoids per-tick page COW copies and keeps pages hot.
    const purr_game *g = c->game;
    uint32_t remaining = from;
    // One range of skipped snapshots is kept: a run from after an earlier one leaves that as it is
    const bool try_in_place = c->miss_streak >= 2u && c->ahead > from + 2u
        && !(c->skipped_from < c->skipped_to && c->skipped_from <= from) && !g->predict_far && !g->client_state && !c->peers;
    uint32_t keep_from = c->ahead > 0u ? c->ahead - 1u : 0u;
    if (try_in_place && c->desc.correct_views && c->presented) {
        const uint32_t earliest = c->presented_previous && c->presented_tick > 0u
            ? c->presented_tick - 1u : c->presented_tick;
        if (earliest > from && earliest < keep_from) keep_from = earliest;
    }
    if (try_in_place && keep_from > from + 1u && (c->replay_work || (c->replay_work = calloc(1, g->world_size)))) {
        for (uint32_t t = from + 1u; t < keep_from; t++) {
            if (world_kept(c, t)) {
                preserve_view_before_free(c, t);
                free_world(g, world_at(c, t));
            }
        }
        g->copy_world(c->replay_work, world_at(c, from));
        c->skipped_from = from + 1u;
        c->skipped_to = keep_from;
        for (uint32_t t = from; t < keep_from; t++) {
            if (t + 1u == keep_from) capture_view_correction(c, keep_from);
            run_predicted_in(c, c->replay_work, t, false);
            if (g->uses_finish && g->ended(c->replay_work)) {
                // Publish this earlier endpoint, even if it would otherwise
                // have been an intermediate world with no saved snapshot.
                c->ahead = keep_from = c->skipped_to = t + 1u;
                break;
            }
        }
        preserve_view_slot(c, keep_from);
        void **dst = &c->worlds[keep_from % c->ring];
        void *old = *dst;
        *dst = c->replay_work;
        c->replay_work = old;
        free_world(g, c->replay_work);
        finish_view_rewrite(c, keep_from);
        remaining = keep_from;
    } else {
        if (from + 1u <= c->skipped_from || from <= c->verified) {
            c->skipped_from = c->skipped_to = 0u;
        } else if (from + 1u < c->skipped_to) {
            c->skipped_to = from + 1u;
        }
    }
    for (uint32_t t = remaining; t < c->ahead; t++) {
        capture_view_correction(c, t + 1u);
        run_predicted(c, t);
        if (finished_at(c, t + 1u)) c->ahead = t + 1u;
    }
    if (profile) profile->again = false;
    if (rolls) profile_rollback(c, profile, rollback_began);
    c->rerunning = false;
    c->again += c->ahead - from;
}

// The predicted ticks from `from` on, again: the ones before it stand. Those run beside them go: what these had wrong,
// those may have too.
static void predict_from(purr_client *c, const uint32_t from)
{
    anew_drop(c);
    predict_rest(c, from);
}

// From the verified world, the predicted ticks again.
static void predict_again(purr_client *c)
{
    predict_from(c, c->verified);
}

// A tick it ran as if the others had let go is within its guess once enough
// ticks before it are confirmed: it runs again with their last inputs, and so
// do the ticks after it, which started from its world. So while a player goes
// on as they were, each tick confirmed moves where they let go a tick on, and
// the ticks past that run again.
//
// Gives the first such tick, or `news` where the inputs that came have an earlier one run again: both are one run of them
static uint32_t guessed_otherwise(purr_client *c, const uint32_t news)
{
    if (c->input_guessed < c->verified || c->input_guessed >= c->ahead) c->input_guessed = UINT32_MAX;
    if (c->let_go >= c->ahead || c->let_go < c->verified) c->let_go = UINT32_MAX; // No tick it has was run that way
    return c->let_go < news && c->let_go - c->verified < c->guess ? c->let_go : news;
}

static void keep_guessing(purr_client *c)
{
    if (!rollback_due(c)) return;
    const bool let_go = guessed_otherwise(c, UINT32_MAX) != UINT32_MAX;
    const uint32_t from = guessed_otherwise(c, early_predict_from(c, let_go));
    if (from != UINT32_MAX) predict_rest(c, from);
}

// Whether the predicted ticks after `tick` stand: what was near came out as `predicted`, and nothing they alone used changed.
// Those that do are given what no code of the match reads of the others' inputs (give_unread)
static bool keep_near(purr_client *c, const void *predicted, const void *confirmed, const uint32_t tick)
{
    const purr_game *g = c->game;
    if (!g->near_same(predicted, confirmed, &c->near_players, purr_player_from_index(c->player))) return false;
    for (uint32_t slot = 0; g->give_unread && g->world_input && slot < c->players; slot++) {
        if (slot == (uint32_t)c->player || !purr_players_has(&c->near_players, slot)) continue;
        g->world_input(confirmed, slot, c->scratch);
        give_unread(c, tick - 1u, slot, c->scratch); // The input of the tick that came out as `confirmed`
    }
    for (uint32_t t = tick + 1u; g->near_carry && t <= c->ahead; t++) {
        if (!world_kept(c, t)) continue;
        if (!g->near_carry(world_at(c, t), predicted, confirmed)) return false;
        if (c->arrivals) arrivals_note(c, world_at(c, t), t);
    }
    return true;
}

#include "session_anew.h"

static int64_t input_clock(const purr_client *c)
{
    return c->clock_base + (int64_t)ticks_in(c->now - c->clock_start, c->tick_rate);
}

static uint32_t consensus_limit(const purr_client *c);
static uint32_t consensus_inline(const purr_client *c);

// Stop sampling at the room limit. The clock keeps running for a client
// playing with input delay so it can still reach the last closed tick.
static int64_t due_input(const purr_client *c)
{
    const int64_t due = input_clock(c);
    return c->consensus && due > consensus_limit(c) ? consensus_limit(c) : due;
}

// ...and the tick it should have run by now: its input delay short of that.
static int64_t due_tick(const purr_client *c)
{
    return input_clock(c) - (int64_t)c->delay;
}

// Its clock: ahead of the server by its lead, and by the round trip it takes
// to get there (`trip`, in ticks), from where the server was as it said its
// tick was `server`. What the server says of its inputs' wait is about
// another clock until a tick sampled by this one has run (early_settled).
static void set_clock(purr_client *c, const uint32_t server, const uint32_t trip)
{
    c->clock_start = c->now;
    c->clock_base = (int64_t)server + c->desc.lead + (c->desc.lead ? trip : 0u);
    c->clock_slow = 0.0;
    c->clock_recover = false;
    c->excess_updates = 0;
    c->early_heard_of = c->early_missed = 0; // What it heard was about another clock
    c->early_settling = true;
    c->hold_until = c->now;
}

// No input is sampled for the ticks before `tick`: the server runs them
// without one of this machine's, as this machine predicts them, and what's
// sent starts after them (send_client).
static void skip_inputs(purr_client *c, const uint32_t tick)
{
    if (c->sampled >= tick) return;
    c->sampled = tick;
    c->sampled_from = tick;
}

// The ticks it may sample inputs past: the last one confirmed, or while it
// catches up, the last the server said it ran, which it will have confirmed
// by the time it predicts.
static uint32_t sampled_past(const purr_client *c)
{
    return c->catching_up && c->heard_tick > c->verified ? c->heard_tick : c->verified;
}

// Catching up can take several frames, or pause again before it finishes.
// Keep new samples at the first tick that can still arrive in time now,
// without changing inputs already sampled or restarting the catch-up.
static void skip_old_inputs(purr_client *c)
{
    int64_t soonest = due_input(c) - (int64_t)c->desc.lead;
    if (soonest < (int64_t)c->heard_tick) soonest = c->heard_tick;
    const int64_t most = (int64_t)sampled_past(c) + c->w.prediction - 1;
    if (soonest > most) soonest = most;
    skip_inputs(c, (uint32_t)soonest);
}

// It's behind what the server ran by more than it runs in an update: a world that just came, as old as it took to come, or
// this machine stopped for a while (a breakpoint, a sleeping tab), or heard nothing for longer than it predicts. It catches up
// with what's confirmed before it predicts again (play): a tick predicted from a world that old is a guess the server's ticks
// since then put right one by one, each running every tick after it again.
//
// What it had predicted goes. No input is sampled for a tick that can't be in time: its clock keeps its inputs `lead` ticks
// early, so the first that can is that far before the clock's, and never one the server said it ran. From there its inputs go
// by its clock, so the server has them in time while it catches up; what the server says of their wait meanwhile only
// counts where its ticks take long (inputs_first).
static void fall_behind(purr_client *c)
{
    anew_drop(c);
    if (c->ahead > c->verified) {
        reset_view_correction(c); // What views drew isn't there to correct from
        c->ahead = c->verified;
    }
    c->let_go = c->input_guessed = c->far_from = c->far_carry = UINT32_MAX;
    c->skipped_from = c->skipped_to = 0u;
    c->miss_streak = 0u;
    c->stale_pending = false;
    c->stale_ticks = 0u;
    c->catching_up = true;
    skip_old_inputs(c);
    c->early_settling = true;
}

// A moment's allowance of the server's ticks: CATCH_UP_TICKS at the most, and twice what passes between its updates where
// that's more, so a machine whose frames are long still gains on the server. With a clock (purr_client_desc.now_ns), a game
// whose ticks are dear takes half the time between its updates at the most, so its frames stay about as long: but always as
// many ticks as came due since its last update, and one, or it would never be level, up to CATCH_UP_TICKS mandatory ticks.
// Past those the time budget applies: a machine that can't run the match's ticks in the time they take falls behind, which
// the server answers with the world again, rather than its frames growing longer each time.
//
// It's a moment's allowance, not a call's: a session updates its client twice
// in a frame, at the same time (purr_session_update), and the second has
// what the first left. An update's length is the shorter of the last two
// moments': one long frame isn't a slow machine, and a frame that catching up
// made long doesn't ask for more of the same.
static void catch_up_room(purr_client *c)
{
    if (c->now == c->played) return; // The same moment again
    const double took = c->now > c->played ? c->now - c->played : 0.0; // A host's time that went back is no time
    const double steady = took < c->took_before ? took : c->took_before;
    c->took_prior = c->took_before;
    c->took_before = took;
    c->played = c->now;
    const double twice = 2.0 * steady * (double)c->tick_rate + 0.5;
    const double due = took * (double)c->tick_rate + 1.0;
    c->room = (catch_up){
        .most = twice > (double)CATCH_UP_TICKS ? (twice < 65536.0 ? (uint32_t)twice : 65536u) : CATCH_UP_TICKS,
        .least = due < (double)CATCH_UP_TICKS ? (uint32_t)due : CATCH_UP_TICKS,
        .time = (uint64_t)(steady * 0.5e9),
    };
    c->ran_now = 0;
    c->began_now = 0;
}

// What `fresh` has goes out to the handlers `as` says, as sent in `tick`, and it's let go.
static void hand_over(purr_client *c, purr_event_log *fresh, const uint32_t tick, const uint8_t as)
{
    for (uint32_t at = 0; at < fresh->size;) {
        purr_heard *heard = (purr_heard *)(fresh->bytes + at);
        at += heard->size;
        heard->tick = tick; // The session's count, as its ticks' events have
        if (heard->wants & as) purr_event_log_copy(c->desc.events, fresh, heard, as);
    }
    purr_event_log_free(fresh);
}

// What a game's code records of a world against the one this machine had (purr_game.hear_arrived, hear_changed)
typedef void (*hear_fn)(const void *world, const void *had, purr_event_log *events);

// What `hear` says of `world` against `had` goes out to the handlers `as` says, as
// shown in `tick`.
static void hear_beyond(purr_client *c, const hear_fn hear, const void *world, const void *had, const uint32_t tick,
                        const uint8_t as)
{
    purr_event_log fresh = {0};
    hear(world, had, &fresh);
    hand_over(c, &fresh, tick, as);
}

// What the match's start sent (start_heard, its server's on this machine) to the world and to the entities `world`,
// its first, still has goes out to its local handlers as sent in `tick`, after what became available (hear_arrived):
// the lines the EarlySpawned and Spawned handlers of the scene's entities showed are heard beside the server that
// started the match. A player on another machine runs no start, and hears none of it.
static void hear_start(purr_client *c, const void *world, const uint32_t tick)
{
    const purr_event_log *out = c->desc.events;
    if (c->start_heard.count && c->game->hear_start && out && out->taken) {
        purr_event_log fresh = {0};
        c->game->hear_start(world, &c->start_heard, &fresh);
        hand_over(c, &fresh, tick, PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED);
    }
    purr_event_log_free(&c->start_heard);
}

// `world` came for `tick`, and isn't among its worlds yet. The entities in it
// that this machine didn't have become available now: its local handlers
// hear Shown as the world has them (purr_game.hear_arrived). Of a debugger's edit (WELCOME_EDIT), they hear
// Changed of the fields it had otherwise (hear_changed).
// Which it had: before its first world, those of the world it was made with
// (purr_client_desc.base), if any. After, for the handlers that hear ticks as
// this machine runs them, those of its own world at that tick, as it has heard
// the ticks up to it; and for the handlers that hear ticks once they're
// confirmed, those of its last confirmed world, as the ticks since never were.
static void hear_against(purr_client *c, const hear_fn hear, const void *world, const uint32_t tick)
{
    const purr_event_log *out = c->desc.events;
    if (!hear || !out || !out->taken) return;
    const void *ran = c->had, *sure = c->had;
    if (c->loaded) { // Its worlds are those from `verified` to `ahead`
        uint32_t at = tick < c->verified ? c->verified : tick > c->ahead ? c->ahead : tick;
        if (!world_kept(c, at)) at = c->verified;
        ran = world_at(c, at);
        sure = world_at(c, c->verified);
    }
    if (ran == sure) {
        hear_beyond(c, hear, world, ran, tick, PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED);
        return;
    }
    hear_beyond(c, hear, world, ran, tick, PURR_HEARD_PREDICTED);
    hear_beyond(c, hear, world, sure, tick, PURR_HEARD_VERIFIED);
}

static void hear_arrived(purr_client *c, const void *world, const uint32_t tick)
{
    hear_against(c, c->game->hear_arrived, world, tick);
}

static void hear_visibility_tick(purr_client *c, const void *world, const void *had,
                                 const pending_frame *frame, const uint32_t tick)
{
    if (!c->game->hear_visibility || !c->desc.events || !c->desc.events->taken) return;
    purr_event_log fresh = {0};
    c->game->hear_visibility(world, had, frame ? frame->destroyed : NULL,
                             frame ? frame->destroyed_count : 0u, &fresh);
    const purr_heard_tick *run = c->hearing.ticks ? &c->hearing.ticks[tick % c->hearing.ring] : NULL;
    for (uint32_t at = 0; at < fresh.size;) {
        purr_heard *heard = (purr_heard *)(fresh.bytes + at);
        at += heard->size;
        uint64_t predicted_handlers = heard->handlers;
        uint64_t verified_handlers = heard->handlers;
        // A genuine spawn in the locally run tick may already have emitted
        // Shown. Preserve each listener's once-only delivery through replay.
        if (run && run->used && run->tick == tick) {
            for (uint32_t i = 0; i < run->count; i++) {
                if (run->marks[i].event == heard->event && purr_entity_equal(run->marks[i].target, heard->target)) {
                    predicted_handlers &= ~run->marks[i].handlers;
                }
            }
            for (uint32_t prev = 0; prev < run->run.size;) {
                const purr_heard *earlier = (const purr_heard *)(run->run.bytes + prev);
                prev += earlier->size;
                if (earlier->event == heard->event && purr_entity_equal(earlier->target, heard->target)) {
                    verified_handlers &= ~earlier->handlers;
                }
            }
        }
        heard->tick = tick;
        const uint64_t handlers = heard->handlers;
        if ((heard->wants & PURR_HEARD_PREDICTED) && (predicted_handlers || heard->event == PURR_HEARD_ROWS)) {
            heard->handlers = predicted_handlers;
            purr_event_log_copy(c->desc.events, &fresh, heard, PURR_HEARD_PREDICTED);
        }
        if ((heard->wants & PURR_HEARD_VERIFIED) && (verified_handlers || heard->event == PURR_HEARD_ROWS)) {
            heard->handlers = verified_handlers;
            purr_event_log_copy(c->desc.events, &fresh, heard, PURR_HEARD_VERIFIED);
        }
        heard->handlers = handlers;
    }
    purr_event_log_free(&fresh);
}

static void suppress_guessed_lifecycle(purr_client *c, const uint32_t tick)
{
    purr_heard_tick *run = c->hearing.ticks ? &c->hearing.ticks[tick % c->hearing.ring] : NULL;
    if (run && run->used && run->tick == tick) {
        // Verified lifecycle handlers receive the server's actual event state,
        // never the component copies from an incomplete client's guessed tick.
        uint32_t kept = 0, count = 0;
        for (uint32_t at = 0; at < run->run.size;) {
            purr_heard *heard = (purr_heard *)(run->run.bytes + at);
            at += heard->size;
            // A guessed destruction cannot suppress verified Hidden when the
            // authoritative event-time policy instead concealed the entity.
            if (heard->event == PURR_HEARD_DESTROYED_CAUSE) continue;
            if (heard->wants & (PURR_HEARD_LIFECYCLE | PURR_HEARD_JOURNALED)) heard->handlers = 0;
            const uint32_t size = heard->size;
            if (kept != at - size) memmove(run->run.bytes + kept, heard, size);
            kept += size;
            count++;
        }
        run->run.size = kept;
        run->run.count = count;
    }
}

static void hear_authoritative_events(purr_client *c, purr_event_log *events, const uint32_t tick)
{
    if (!c->desc.events || !c->desc.events->taken) return;
    if (tick != UINT32_MAX) suppress_guessed_lifecycle(c, tick);
    for (uint32_t at = 0; at < events->size;) {
        purr_heard *heard = (purr_heard *)(events->bytes + at);
        at += heard->size;
        const uint32_t event_tick = tick == UINT32_MAX ? heard->tick : tick;
        if (heard->event == PURR_HEARD_DESTROYED_CAUSE) {
            // Generated local delivery uses this private cause when comparing
            // the last presented and current frame endpoints. It has no
            // listener bits and must never reach a game event handler.
            heard->tick = event_tick;
            purr_event_log_copy(c->desc.events, events, heard, PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED);
            continue;
        }
        purr_heard_tick *run = c->hearing.ticks ? &c->hearing.ticks[event_tick % c->hearing.ring] : NULL;
        const uint64_t handlers = heard->handlers;
        uint64_t predicted = handlers;
        if (run && run->used && run->tick == event_tick && heard->event != PURR_HEARD_ROWS) {
            for (uint32_t i = 0; i < run->count; i++) {
                const purr_heard_mark *mark = &run->marks[i];
                const bool same = purr_entity_equal(mark->target, heard->target)
                    && ((heard->wants & PURR_HEARD_LIFECYCLE) || mark->same == heard->same);
                if (mark->event == heard->event && same) predicted &= ~mark->handlers;
            }
        }
        heard->tick = event_tick;
        if ((heard->wants & PURR_HEARD_PREDICTED) && (predicted || heard->event == PURR_HEARD_ROWS)) {
            heard->handlers = predicted;
            purr_event_log_copy(c->desc.events, events, heard, PURR_HEARD_PREDICTED);
        }
        if ((heard->wants & PURR_HEARD_VERIFIED) && (handlers || heard->event == PURR_HEARD_ROWS)) {
            heard->handlers = handlers;
            purr_event_log_copy(c->desc.events, events, heard, PURR_HEARD_VERIFIED);
        }
        heard->handlers = handlers;
    }
}

// Asks for the world after a world or a repair that came and couldn't be used: for what it asked already, where it
// did (a world that differed is a resync when it comes, however many transfers that took), and with no reason
// otherwise. A repair that can't be used says nothing of this machine's world: what a repair is for (a tick that
// came out otherwise on a client that sees part of the world) is what something hidden from it looks like.
static void ask_again(purr_client *c)
{
    if (!c->need_snapshot) c->need_snapshot = true;
    c->repair_tick = 0;
    c->repair_stream = false;
}

static void adopt_world(purr_client *c, void *world, uint32_t tick);

// A world that comes in place of the ticks from the last this machine confirmed to `tick` brought what handlers that wait
// for confirmation take of them: they hear it as those ticks would have told them. A machine whose first world it is came
// after them, and hears nothing.
static void hear_skipped(purr_client *c, const purr_event_log *events, const uint32_t left_out, const uint32_t tick)
{
    purr_event_log *out = c->desc.events;
    if (!c->loaded || !out || !out->taken) return;
    uint32_t at = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(events, &at));) {
        if (heard->tick >= c->verified && heard->tick < tick) purr_event_log_copy(out, events, heard, PURR_HEARD_VERIFIED);
    }
    c->events_missed += left_out;
}

// A confirmed endpoint can keep only complete, recent predictions after it: as much again where others are run meanwhile
static bool can_keep_near(const purr_client *c, uint32_t tick)
{
    const double age = (double)(tick - c->far_since), most = FAR_STALE_SECONDS * (double)c->tick_rate;
    return c->game->near_same && tick > c->far_from && tick < c->ahead && !c->stale_pending
        && world_kept(c, tick) && (age <= most || (age <= 2.0 * most && anew_pays(c)));
}

// The predicted ticks after `tick` stand, as it was confirmed as `near_kept`. Once the next one would have them run again
// for the age of what they leave out: where none of it changed, or there is none, they're as new as if they had
static void far_as_new(purr_client *c, const uint32_t tick)
{
    const purr_game *g = c->game;
    if (!g->near_whole || (double)(tick + 1u - c->far_since) <= FAR_STALE_SECONDS * (double)c->tick_rate) return;
    if (g->near_whole(c->near_kept, world_at(c, tick), &c->near_players, purr_player_from_index(c->player))) c->far_since = tick;
}

static void load_snapshot(purr_client *c)
{
    const purr_game *g = c->game;
    const uint32_t tick = c->snapshot_tick;
    const bool repair = c->snapshot_kind == SEND_CLIENT_REPAIR || c->snapshot_kind == SEND_CLIENT_PATCH;
    // Built from the world it answered these pages' hashes with, if it did
    const void *base = c->answered && c->answered_tick == tick ? c->base : NULL;
    void *world = calloc(1, g->world_size);
    purr_entity *destroyed = NULL;
    uint32_t destroyed_count = 0;
    purr_event_log journal = {0};
    uint8_t *kept_bytes = NULL;
    uint32_t kept_size = 0;
    bool by_changes = false;
    const purr_server *mirror = c->mirror && c->mirror->game == g ? c->mirror : NULL; // Its world is the server's
    if (world && mirror) g->copy_world(world, mirror->world);
    // What it said of its own run, where this may have been made against it
    const own_run *own = repair && c->loaded && c->own.kept && c->own.from == c->verified && c->own.to == tick ? &c->own : NULL;
    // One budget for what's read here and what the game's code reads
    purr_budget budget = {.left = purr_memory_world_most()};
    const purr_engine *const engine = purr_engine_of(g);
    purr_budget_use(&budget);
    engine->budget_use(&budget);
    const pending_frame *target_frame = repair && tick > 0u ? &c->frames[(tick - 1u) % c->w.history] : NULL;
    const bool has_frame_hash = target_frame && target_frame->tick == tick - 1u && target_frame->data
        && target_frame->had == target_frame->pieces && !target_frame->invalid && target_frame->size >= 8u;
    const uint64_t known_hash = has_frame_hash ? frame_hash(target_frame) : 0u;
    const uint8_t *bytes = c->snapshot;
    uint32_t size = c->snapshot_size, left_out = 0;
    purr_event_log skipped = {0};
    const bool front = !c->snapshot_events || purr_skipped_read(g, &bytes, &size, tick, c->verified, &skipped, &left_out);
    bool ok = world && front && (mirror ? !repair : g->client_state
        ? unpack_client_state(g, world, repair && c->loaded ? world_at(c, c->verified) : NULL, own,
            purr_player_from_index(c->player), c->verified, tick, has_frame_hash, known_hash,
            bytes, size, &destroyed, &destroyed_count, &journal,
            c->taken_world, c->taken_bytes, c->taken_size, &kept_bytes, &kept_size,
            c->repair_candidate, c->repair_candidate_size, &by_changes)
        : g->unpack_delta(world, base, bytes, size));
    engine->budget_use(NULL);
    purr_budget_use(NULL);
    const bool refused = budget.refused && !ok;
    for (uint32_t at = 0; ok && repair && at < journal.size;) {
        const purr_heard *heard = (const purr_heard *)(journal.bytes + at);
        at += heard->size;
        if (heard->tick < c->verified || heard->tick >= tick) ok = false;
    }
    c->got_number = c->snapshot_number;
    stop_receiving(c);
    drop_repair_candidate(c);
    c->answered = false;
    const bool against_own = own != NULL;
    drop_own_run(g, &c->own);
    if (!ok) { // Asked for again, whole if it was built from a world of its own
        free(kept_bytes);
        free_world(g, world);
        free(world);
        free(destroyed);
        purr_event_log_free(&journal);
        purr_event_log_free(&skipped);
        if (refused) {
            refuse_world(c);
            return;
        }
        if (against_own && c->repair_tick) {
            // Two sums can be the same of what isn't (once in 65,536): the same repair, made against nothing of its own
            c->own_refused = c->verified + 1u;
            return;
        }
        c->asset_failed = true;
        if (base) c->base_failed = true;
        ask_again(c);
        return;
    }
    if (repair) {
        const uint32_t from = c->verified;
        pending_frame *frame = &c->frames[(tick - 1u) % c->w.history];
        const bool has_frame = frame_complete(c, frame, tick - 1u);
        // A repair for ticks it isn't at is left; one that doesn't give the server's world was built on a world of
        // this machine's that isn't the server's
        const bool late = !c->loaded || tick <= from || tick > c->server_tick;
        const bool differs = !late && has_frame
            && !same_half(g->client_hash(world, purr_player_from_index(c->player)), frame_hash(frame));
        if (late || differs) {
            free_world(g, world);
            free(world);
            free(destroyed);
            purr_event_log_free(&journal);
            ask_again(c);
            free(kept_bytes);
            return;
        }
        if (by_changes) drop_taken(c); // What it was loaded from is no longer the world it has: nothing to reload over
        if (kept_bytes) {
            if (!c->taken_world) c->taken_world = purr_alloc_zeroed(1, g->world_size);
            g->copy_world(c->taken_world, world);
            free(c->taken_bytes);
            c->taken_bytes = kept_bytes;
            c->taken_size = kept_size;
        }
        ask_filters(c, world, tick);
        // A failed attempt to run the first tick already overwrote its
        // prediction. A repair frame skipped it, and later ticks are intact.
        const bool keep = !c->consensus && can_keep_near(c, tick)
            && (tick > from + 1u || (has_frame && (frame->data[8] & FRAME_REPAIR)))
            && keep_near(c, world_at(c, tick), world, tick);
        anew_drop(c);
        capture_view_correction(c, from + 1u);
        if (c->correction_pending && tick != from + 1u) capture_view_correction(c, tick);
        for (uint32_t t = from; t < tick; t++) suppress_guessed_lifecycle(c, t);
        hear_authoritative_events(c, &journal, UINT32_MAX);
        purr_event_log_free(&journal);
        const pending_frame transition = {.destroyed = destroyed, .destroyed_count = destroyed_count};
        hear_visibility_tick(c, world, world_at(c, from), &transition, tick - 1u);
        free(destroyed);
        preserve_view_slot(c, tick);
        g->copy_world(world_at(c, tick), world);
        if (g->share_filters) g->share_filters(world_at(c, tick), world);
        note_born(c, world, tick, tick - from); // None of these ticks ran here. This is the nearest to where it began there is
        free_world(g, world);
        free(world);
        finish_view_rewrite(c, tick);
        if (tick == from + 1u) purr_hearing_confirm(&c->hearing, from);
        else {
            // Intermediate snapshots were replaced by a complete endpoint.
            // Only the server journal can establish events in that interval.
            purr_hearing_skip_to(&c->hearing, tick);
            c->first_tick = tick;
            c->verified_view = (double)tick;
            // Sampling still refers to the last frame actually presented,
            // until the host presents a frame from this corrected endpoint.
        }
        owe_late(c, tick);
        for (uint32_t i = 0; i < c->w.history; i++) {
            if ((c->frames[i].data || c->frames[i].brief) && c->frames[i].tick < tick) drop_frame(&c->frames[i]);
        }
        c->verified = tick;
        c->repairs++;
        c->repaired_at = c->now;
        c->own_refused = 0;
        c->repair_stream = c->snapshot_stream;
        c->repair_tick = c->repair_stream ? tick + 1u : 0u;
        c->need_snapshot = false;
        if (c->ahead < tick) { c->ahead = tick; skip_inputs(c, tick); }
        if (c->catching_up) c->verified_view = (double)tick;
        if (!settled_finish(c) && c->ahead > tick) {
            if (keep) {
                c->far_from = tick;
                c->near_skips++;
                c->miss_streak = 0u;
            } else predict_again(c);
        }
        return;
    }
    if (kept_bytes) {
        if (!c->taken_world) c->taken_world = purr_alloc_zeroed(1, g->world_size);
        g->copy_world(c->taken_world, world);
        free(c->taken_bytes);
        c->taken_bytes = kept_bytes;
        c->taken_size = kept_size;
    }
    drop_base(c);
    c->base_failed = false;
    // The world is as old as it took to come: what views drew, and what it
    // had predicted, have nothing to do with it. It starts from this world,
    // behind, and catches up with the ticks since before it predicts (fall_behind).
    reset_view_correction(c);
    c->let_go = c->input_guessed = c->far_from = c->far_carry = UINT32_MAX;
    hear_skipped(c, &skipped, left_out, tick); // Before what the world itself has to tell
    purr_event_log_free(&skipped);
    if (g->client_state && g->hear_visibility && !mirror) {
        const pending_frame transition = {.destroyed = destroyed, .destroyed_count = destroyed_count};
        hear_visibility_tick(c, world, c->loaded ? world_at(c, c->verified) : c->had, &transition, tick);
    } else {
        hear_arrived(c, world, tick); // Against its old worlds, before this one takes their place
    }
    if (c->snapshot_edit && c->loaded) hear_against(c, g->hear_changed, world, tick);
    free(destroyed);
    hear_authoritative_events(c, &journal, UINT32_MAX);
    purr_event_log_free(&journal);
    if (!c->loaded) hear_start(c, world, tick);
    drop_had(c);
    adopt_world(c, world, tick);
}

// Takes ownership of a complete world, either unpacked from a server or
// constructed locally from the seed agreed on for a consensus room.
static void adopt_world(purr_client *c, void *world, const uint32_t tick)
{
    const purr_game *g = c->game;
    anew_drop(c);
    void **slot = &c->worlds[tick % c->ring];
    free_world(g, *slot);
    free(*slot);
    *slot = world;
    const bool first = !c->loaded;
    if (first) forget_owed(c, tick);
    else owe_late(c, tick);
    c->owed_until = tick; // (A world from before what it knew runs its ticks again)
    const bool differed = c->need_snapshot == WORLD_DIFFERS;
    if (differed) compare_difference(c, world, tick); // Before the frames up to it are dropped
    else c->differed_waiting = false;
    // The ticks before it were never confirmed one by one: what they sent stays unsaid
    purr_hearing_skip_to(&c->hearing, tick);
    c->loaded = true;
    // One for the very tick it had just prepared, with that still to do (the match went back to there): it prepares it
    // again, and what the first time sent is gone with the world it was in
    if (g->prepare_pending && g->prepare_pending(world)) purr_event_log_clear(&c->preparation_events);
    c->first_tick = tick;
    c->kept_from = 0; // Nothing before first_tick is asked for
    c->need_snapshot = false;
    c->repair_tick = 0;
    c->repair_stream = false;
    c->commands_need_world = false;
    c->verified = c->ahead = tick;
    arrivals_start(c, tick);
    c->skipped_from = c->skipped_to = 0u;
    c->miss_streak = 0u;
    c->stale_pending = false;
    c->stale_ticks = 0u;
    c->verified_view = (double)tick;
    c->presented_view = (purr_view_time){0};
    // The server ran the ticks up to where it was as it sent the world
    if (c->server_tick > c->heard_tick) c->heard_tick = c->server_tick;
    if (tick > c->heard_tick) c->heard_tick = tick;
    for (uint32_t i = 0; i < c->w.history; i++) {
        if (c->frames[i].tick < tick) drop_frame(&c->frames[i]);
    }
    if (first) {
        c->state = PURR_SESSION_CONNECTED;
        c->sampled = tick;
        c->sampled_from = tick;
        // The moment the world came in has an update's worth to run, as any
        c->played = c->now;
        c->took_before = c->took_prior = 0.0;
        c->room = (catch_up){.most = CATCH_UP_TICKS, .least = 1u, .time = 0u};
        c->ran_now = 0;
        c->began_now = 0;
        // Ahead of the server by its lead, and the round trip it takes to get
        // there: from where the server was as it sent the world, which may
        // have taken a while (and a round trip more for its pages' hashes)
        const uint32_t trip = (uint32_t)ticks_in((double)c->rtt_ms / 1000.0, c->tick_rate);
        // Once the trip exceeds the configured lead, cover the tick
        // boundary lost to rounding before wait reports tune the clock.
        // Rooms also allow a polling frame, even on a short trip.
        const bool paced = c->desc.lead_frame && c->desc.sample && g->set_input && !c->consensus;
        const uint32_t sample_trip = paced && c->desc.server.kind == PURR_ADDRESS_ROOM
            ? (uint32_t)ticks_in((double)c->rtt_ms / 1000.0 + EARLY_FRAME, c->tick_rate) + 1u
            : trip + (paced && trip > c->desc.lead ? 1u : 0u);
        set_clock(c, c->server_tick > tick ? c->server_tick : tick, sample_trip);
        // On a short direct trip keep its fraction. Otherwise the first
        // poll can miss the server boundary even on a millisecond link.
        if (paced && c->desc.lead && c->desc.server.kind != PURR_ADDRESS_ROOM && trip == 0)
            c->clock_start -= (double)c->rtt_ms / 1000.0;
        c->early_from = c->now;
        c->early_eased = c->early_again = c->early_wait = 0.0;
        c->held_from = c->held_to = c->stood_from = c->stood_to = 0;
        // Its input delay (purr_prediction): none to start with, when it
        // predicts. When it doesn't, enough that a tick's frame has come by the
        // time it runs the tick: the lead and round trip its inputs go ahead
        // by, and half a round trip more for the frame to come back, and a
        // little for the frame to be late by. Not more than its inputs' ring
        // holds (windows.inputs) less what the clock runs ahead meanwhile.
        c->predicts = g->prediction != PURR_PREDICTION_DELAY;
        c->delay_cap = c->w.prediction > 8u ? c->w.prediction - 8u : 0u;
        const uint32_t delay = c->desc.lead ? c->desc.lead + trip + (trip + 1u) / 2u + 2u : 0u;
        c->delay = c->predicts ? 0u : delay < c->delay_cap ? delay : c->delay_cap;
        c->tick_cost = 0.0;
        c->rerun_count = 0u;
        c->rerun_at = c->rolled_back_at = 0.0;
        c->rerunning = false;
        c->resim_now = 0.0;
        c->resim_load = 0.0;
        c->delay_at = 0.0;
        c->lead_mean = 0.0;
        c->rollback_now = 0.0;
        c->most_now = 0.0;
        c->slack_since = c->now;
        c->delay_hold_until = c->now + (double)c->rtt_ms / 1000.0 + 3.0 / c->tick_rate;
    } else if (differed) {
        c->resyncs++; // Sent again because it found its own otherwise than the server's
    } else {
        c->world_resends++; // ...or with nothing wrong with the one it had
    }
    fall_behind(c);
}

static inline uint32_t pack_sample(purr_client *c, uint32_t tick, uint8_t *packed)
{
    const purr_game *g = c->game;
    c->desc.sample(c->desc.user, tick, c->input);
    if (c->owed) {
        g->owe_input(c->owed, c->input);
        free(c->owed);
        c->owed = NULL;
    }
    press_again(c, tick);
    if (g->set_view_time) g->set_view_time(c->input, c->presented_view);
    return g->write_input(c->input, packed, g->max_input_bytes);
}

// How long ago by its clock the tick before `tick + 1` came, in WAITS: how late an input sampled for `tick` now is
static double sampled_late(const purr_client *c, const uint32_t tick)
{
    const double at = (double)((int64_t)tick + 1 - c->clock_base) / (double)c->tick_rate + c->clock_start;
    return c->now > at ? (c->now - at) * WAITS : 0.0;
}

// After a frame longer than most, an input for the ticks that came meanwhile would reach the server when it had run them, and
// a tap in it count later still (press_again). So those have none, which the server goes on without as if it were late,
// and the input waits here for the next tick, with the tap in it. By what the network takes of late (early_reach). Never
// twice in a row: a network that got worse is only heard of by inputs that go.
static void hold_input(purr_client *c, const int64_t due)
{
    if (!c->desc.lead_frame || !c->desc.lead || c->consensus || c->catching_up || !c->early_heard_of
        || c->sampled == c->held_to || !c->desc.sample || !c->game->set_input) return;
    // (What its clock has still to lose isn't lost, and waits are said in whole parts, down)
    const double reach = c->early_reach + c->early_ahead + c->clock_slow * WAITS + 1.0;
    uint32_t to = c->sampled;
    while ((int64_t)to < due && sampled_late(c, to) > reach) to++;
    if (to == c->sampled) return;
    c->held_from = c->sampled;
    c->held_to = to;
    skip_inputs(c, to);
}

// Samples this machine's input for the next tick to have one, which goes out
// to the server, and in when that tick runs.
static void sample_input(purr_client *c)
{
    const purr_game *g = c->game;
    const uint32_t tick = c->sampled;
    if (g->set_input && c->desc.sample) {
        const uint32_t slot = tick % c->w.inputs;
        uint8_t *packed = c->inputs + (size_t)slot * g->max_input_bytes;
        const uint32_t size = pack_sample(c, tick, packed);
        c->input_tick[slot] = size ? tick : UINT32_MAX;
        c->input_size[slot] = (uint16_t)size;
        c->early_lags[tick % EARLY_WAITS] = (float)sampled_late(c, tick);
        c->early_at[tick % EARLY_WAITS] = c->now;
    }
    c->sampled++;
}

// Runs one tick ahead, with the input sampled for it.
static void predict(purr_client *c)
{
    run_predicted(c, c->ahead);
    c->ahead++;
    // It can go back later (a clock set again), and what this took the place of doesn't come back
    if (c->ahead + 2u > c->ring && c->ahead + 2u - c->ring > c->kept_from) c->kept_from = c->ahead + 2u - c->ring;
}

// How the inputs it heard of would have waited with its clock `later` by so much, in WAITS: how many less than `spare`, and
// in `waited` how long all did together. An input goes in the first frame after its tick comes, so a clock a hair later can
// put it off by a whole frame: worked out from when the frames were.
static uint32_t early_less(const purr_client *c, const double later, const double spare, double *waited)
{
    const uint32_t most = (uint32_t)(EARLY_KEEP * (double)c->tick_rate);
    uint32_t count = c->early_heard_of < EARLY_WAITS ? c->early_heard_of : EARLY_WAITS;
    if (count > most && most) count = most;
    const uint32_t frames = c->early_frame_count < EARLY_FRAMES ? c->early_frame_count : EARLY_FRAMES;
    uint32_t less = 0, back = 1; // The frame it's at, from the newest: both go from the newest on
    *waited = 0.0;
    for (uint32_t i = 0; i < count && back <= frames; i++) {
        const uint32_t at = (c->early_heard_of - 1u - i) % EARLY_WAITS;
        if (c->early_by[at] <= 0.0) continue;
        const double due = (double)((int64_t)c->early_ticks[at] + 1 - c->clock_base) / (double)c->tick_rate + c->clock_start
            + later / WAITS;
        while (back < frames && c->early_frames[(c->early_frame_count - back - 1u) % EARLY_FRAMES] >= due) back++;
        if (back == frames) break; // Its frame may be older than those kept
        const double wait = (c->early_by[at] - c->early_frames[(c->early_frame_count - back) % EARLY_FRAMES]) * WAITS;
        if (wait < spare) less++;
        *waited += wait;
    }
    return less;
}

// How much later its clock can be, up to `most`, with no more of its inputs late than may be: 0 where that gains nothing.
// Not where a frame a little early would put many off to the next. Early by EARLY_SPARE where they can be; where frames in
// step leave no such place, just in time.
static double early_later(const purr_client *c, const double most)
{
    const uint32_t heard = c->early_heard_of < EARLY_WAITS ? c->early_heard_of : EARLY_WAITS;
    const uint32_t may = heard / EARLY_LATE_ONE_IN;
    double now, then, past;
    early_less(c, 0.0, 0.0, &now);
    for (int spare = EARLY_SPARE; spare >= 0; spare -= EARLY_SPARE) {
        for (double later = most; later >= (double)EARLY_ROOM; later -= 1.0) {
            if (early_less(c, later, (double)spare - 0.5, &then) > may) continue;
            if (early_less(c, later + (double)EARLY_SPARE, -0.5, &past) > may) continue;
            if (now - then >= (double)EARLY_ROOM * (double)heard * 0.5) return later;
            break;
        }
    }
    return 0.0;
}

// Keeps its inputs as early as they have to be, and no earlier: time an input waits at the server before its tick runs is
// time later that the other players see what this one did, and time further this machine runs ahead, guessing. The server says
// how long this machine's inputs waited for the ticks it last ran (note_wait), and the client goes by the last EARLY_KEEP
// seconds of that.
//
// Over a network (lead_frame) they're as early as has one in EARLY_LATE_ONE_IN late, and no more. What waiting costs and what
// a late input does are both an error others see: with D the time until they see a change and A how far ahead they guess, a
// change of speed by dv is wrong by about dv * (D * D / 2 + 0.75 * D * A), over the time it shows and eases out. A late input
// matters only where it changed, as the server goes on with the last, and then puts the change a tick off: D is a tick more.
// So dv goes out of it, and where a millisecond less no longer pays is where more than one input in ten is late, on every
// network measured. A tap of one tick is lost when it's late, though, which is worse than seen late: that's what keeps it near
// one in a hundred. A lone hitch, or a datagram lost now and then, is within that, and costs no one a wait. A datagram lost
// needs no rule of its own: its inputs come with the next, so they're late ones like others.
//
// Few heard, none may be late: the least counts. A client whose lead is in ticks has them that early, each of them: none on
// the server's machine, whose inputs go straight in.
//
// Late by more than may be, the clock goes ahead at once by what was missing: a network that got worse has said so after a few
// ticks. Early by more than it has to be for EARLY_LOOK seconds and on, its clock loses the difference, a little of each
// update, so no tick stands still. Two machines whose frames go in step can have no wait between one that's more than it
// needs and one that's late, so where going later is what made inputs late it's tried ever more seldom (early_wait). A
// client that sends no inputs has nothing to keep early.
//
// What the server says is about the ticks it ran, so after a clock change and on joining nothing it says counts until a tick
// whose input was sampled by the clock as it is now has run (early_settled). By the tick, never by an assumed round trip: on
// a network that's late or loses datagrams, what was said before the change is still heard well after it.
static void keep_early(purr_client *c)
{
    if (!c->game->set_input || !c->desc.sample || c->now < c->hold_until || c->early_settling) return;
    if (!c->early_heard_of || !c->early_fresh) return;
    c->early_fresh = false;
    const bool shares = c->desc.lead_frame && c->desc.lead;
    const int32_t tick = (int32_t)(WAITS / (double)c->tick_rate + 0.5);
    const int32_t ticks = (int32_t)((double)c->desc.lead * WAITS / (double)c->tick_rate + 0.5);
    // (In its first second it knows too little of its frames: a whole one early, as any of them may be that late)
    const bool starts = c->now < c->early_from + EARLY_START;
    const int32_t frame = (int32_t)(EARLY_FRAME * WAITS + 0.5);
    const int32_t wanted = !shares ? ticks : !starts ? EARLY_SPARE : frame < ticks ? frame : ticks;
    const int32_t room = shares ? EARLY_ROOM : wanted > tick ? tick : wanted > 0 ? wanted : 1;
    const double waited = early_kept(c, c->early_waits, shares);
    if (shares) c->early_reach = early_kept(c, c->early_reaches, true) - c->early_ahead;
    if (waited < (double)(shares && !starts ? 0 : wanted)) {
        c->clock_start -= ((double)wanted - waited) / WAITS;
        c->early_ahead += (double)wanted - waited;
        const bool eased = c->early_eased > 0.0 && c->now - c->early_eased < EARLY_KEEP;
        c->early_wait = !eased || c->early_wait <= 0.0 ? EARLY_KEEP : c->early_wait * 2.0 < EARLY_WAIT_MOST ? c->early_wait * 2.0 : EARLY_WAIT_MOST;
        if (c->now - c->early_from >= EARLY_START) c->early_again = c->now + c->early_wait;
        c->clock_slow = 0.0;
        c->clock_recover = false;
        c->early_settling = true;
    } else if (c->now - c->early_since >= EARLY_LOOK && c->now >= c->early_again && waited >= (double)(wanted + room)) {
        const double later = shares ? early_later(c, waited - (double)wanted) : waited - (double)wanted;
        if (later <= 0.0) {
            c->early_again = c->now + EARLY_LOOK;
            return;
        }
        c->clock_slow = later / WAITS;
        c->early_ahead -= later;
        c->early_eased = c->now;
        c->clock_recover = false;
        c->hold_until = c->now + c->clock_slow / CLOCK_SLOW; // Until it has lost it
        c->early_settling = true;
    }
}

// After a change to its clock, the first tick whose input is sampled when its
// time comes by the clock as it is: the next one, once it has sampled up to
// where the clock is and isn't losing time any more. The inputs it sampled to
// get there went out together, the first of them later than their ticks ask.
static void early_settled(purr_client *c, const int64_t due)
{
    if (!c->early_settling || c->now < c->hold_until || (int64_t)c->sampled < due) return;
    c->early_tick = c->sampled;
    c->early_settling = false;
}

// A clock far ahead comes back at once. Its inputs go no further than a second past what's confirmed (windows.prediction), so
// with its clock past that the server only ever says they wait about that long, and losing it a little of each update
// (keep_early) takes rounds of ten seconds and more, with the others seeing this player a second late. A clock gets there when
// the server's machine stopped for a while: its ticks dropped the time, and this clock didn't.
//
// It's the server's word that says so, never frames that didn't come: in an update that heard from the server, with every tick
// it said it ran run here too, the clock is still past what can be sampled, and a clock set now as a join sets one would be
// within that. A datagram that was long on its way took that long to answer, which puts the clock a join would set as much
// further ahead: only a server whose ticks fell behind the time reads as a clock too far. In two such updates in a row.
//
// The clock is set as a join sets it. What was predicted past it goes, to be run again as the clock gets there, with the
// inputs already sampled for those ticks, which the server has: nothing more is sampled until then.
static void clock_back(purr_client *c)
{
    if (c->heard_update != c->updates || !c->heard_timed) return; // Nothing new from the server in this update
    const uint32_t trip = (uint32_t)ticks_in((double)c->heard_trip_ms / 1000.0, c->tick_rate);
    // A server whose machine stopped runs what it missed over its next updates, and says how much of that is left
    // (keep_owed): this clock is only as far ahead of it as that leaves
    const int64_t joined = (int64_t)c->heard_tick + c->heard_owes + c->desc.lead + (c->desc.lead ? trip : 0u);
    const int64_t most = (int64_t)c->verified + c->w.prediction;
    const bool far = c->verified >= c->heard_tick && due_input(c) > most && joined <= most;
    // A smaller stall fits inside the input window, but can leave each input
    // waiting hundreds of milliseconds for seconds. The same timed reply is
    // evidence even while visibility repairs lag behind the server's tick.
    // Keep a full round trip of lead; slow packets alone don't prove excess.
    //
    // A client that sends no input (a game with none, or no `sample`) loses it
    // the same way, and only this way: keep_early goes by its inputs' waits and
    // it has none, so each time the server stopped for more than MAX_TICKS what
    // the server dropped stayed on this clock for good, one stop on another, and
    // the client showed what the server alone decides (a command's effect, the
    // other players) that much later. The reply that proves the excess is sent
    // to every client, and a clock that slows costs one with no input nothing.
    // What is left is what is left to any client here: a tick over the lead a
    // join sets, and an excess under the margin, which for this one stays.
    const int64_t excess = due_input(c) - joined;
    const uint32_t margin = (uint32_t)ticks_in(CLOCK_EXCESS, c->tick_rate);
    const bool recover = excess > (int64_t)(margin > 2u ? margin : 2u)
        && !(c->clock_recover && c->clock_slow > 0.0);
    c->far = far ? c->far + 1u : 0u;
    c->excess_updates = recover ? c->excess_updates + 1u : 0u;
    const bool reset = c->far >= 2u;
    if (!reset && c->excess_updates < 2u) return;
    c->far = 0;
    c->excess_updates = 0;
    if (!reset) {
        // Never rewind sampled ticks or replace inputs the server already has.
        // A hard reset here would stop fresh controls until those ticks came
        // round again. At half speed there is still a fresh sample every other
        // tick, and the excess drains without replaying old controls locally.
        // The server tick and round trip are rounded down. Keep one more tick
        // so that losing their fractional parts cannot make inputs late.
        c->clock_slow = (double)(excess - 1) / (double)c->tick_rate;
        c->clock_recover = true;
        c->hold_until = c->now + c->clock_slow / CLOCK_RECOVER;
        c->early_heard_of = 0; // The server's time isn't what it was: nor are the waits heard
        c->early_settling = true;
        return;
    }
    set_clock(c, c->heard_tick + c->heard_owes, trip);
    const int64_t run_to = due_tick(c);
    if ((int64_t)c->ahead > run_to) {
        reset_view_correction(c); // Views drew a tick that's gone
        c->ahead = run_to > (int64_t)c->verified ? (uint32_t)run_to : c->verified;
        // The new endpoint may be inside a replay that kept only its
        // last worlds. Rebuild the shorter tail before anyone reads it.
        if (c->skipped_from < c->skipped_to && c->ahead < c->skipped_to) predict_again(c);
    }
}

static void take_server_world(purr_client *c, const purr_server *s);

// On the server's own machine (`mirror`) its worlds are the server's, shared
// as the server ticks (mirror_tick): the frames say nothing it doesn't have,
// so it runs none of them, and only samples its inputs as its clock comes to
// them. Behind the server (its first world came over the loopback as any
// player's does, or a build changed), it takes the server's world whole, as
// it is now.
static void mirror_level(purr_client *c)
{
    const purr_server *s = c->mirror;
    // While the server's tick runs beside the frame (fly_tick), its world is that tick's alone: this
    // player is level with it, or the tick wouldn't be
    if (!s->flying && c->game == s->game && (c->verified != s->tick || c->ahead != s->tick
        || (c->game->prepare_pending && c->game->prepare_pending(world_at(c, c->verified))
            && !c->game->prepare_pending(s->world)))) {
        purr_hearing_skip_to(&c->hearing, s->tick); // Ticks it never heard as they ran, as a world that came
        take_server_world(c, s);
    }
    c->catching_up = false;
}

static void mirror_play(purr_client *c)
{
    mirror_level(c);
    clock_back(c);
    keep_early(c);
    const int64_t due_in = due_input(c);
    const uint32_t past = sampled_past(c);
    skip_inputs(c, c->heard_tick);
    for (uint32_t n = 0; (int64_t)c->sampled < due_in && (c->sampled < past || c->sampled - past < c->w.prediction) && n < 16u; n++) {
        sample_input(c);
    }
    early_settled(c, due_in);
}

static void send_client(purr_client *c, uint32_t fresh);
static void consensus_send_inputs(purr_client *c);
static void consensus_leave_out(purr_client *c);

// A moment begins: what its ticks may take of it, and whether it's behind what the server ran
static void begin_moment(purr_client *c)
{
    catch_up_room(c);
    // The server has run ticks past the last this machine sampled an input
    // for, by more than it runs in an update: it's behind
    if (!c->catching_up && !c->need_snapshot && !c->receiving && c->heard_tick > c->sampled
        && c->heard_tick - c->sampled > c->room.most) {
        fall_behind(c);
    }
    // A room starts with a polling frame in hand. While the join world
    // catches up, two samples can come due together and both still arrive.
    // Skipping the first would make the server hold the preceding input.
    if (c->catching_up) {
        const bool room = c->desc.server.kind == PURR_ADDRESS_ROOM && c->desc.lead_frame
            && !c->consensus && c->desc.sample && c->game->set_input && c->desc.lead;
        if (!room || due_input(c) > (int64_t)c->sampled + c->desc.lead + (int64_t)ticks_in(EARLY_FRAME, c->tick_rate))
            skip_old_inputs(c);
    }
}

// Samples inputs up to where the clock is, as far as their ring goes. `sampled_before` is up to where it had as the update
// began, and `had_samples` whether any were sampled since it last left some out
static void sample_due(purr_client *c, const uint32_t sampled_before, const bool had_samples)
{
    const int64_t due_in = due_input(c);
    const uint32_t past = sampled_past(c);
    // Even a short frame can owe several ticks when keep_early moves
    // the clock. Once the server reaches the next unsampled tick, use
    // the catch-up estimate before consuming a fresh press. Earlier
    // samples are already behind the server in this case.
    // The last server tick can itself be a one-way trip
    // old. After a missed frame use the clock's estimate in that case.
    const bool paused = c->desc.lead_frame
        && c->took_before * c->tick_rate > 2.0 && c->desc.sample && c->game->set_input;
    // Fixed-lead callers can deliberately advance their sample clock in batches.
    // Only a frame-paced guest can infer missed input slots from elapsed time.
    if (c->desc.lead_frame && !c->consensus && c->desc.lead && (c->sampled <= c->heard_tick || paused) && c->took_before > 0.0) {
        skip_old_inputs(c);
        // The ticks this machine stood still for say nothing of how early its inputs have to be. A machine whose every
        // frame is that long didn't stand still: it has to hear how late it is
        if (paused && c->took_before > 2.0 * c->took_prior) {
            c->stood_from = sampled_before;
            c->stood_to = c->sampled;
        }
        // After a gap the host may have run its reported next tick
        // while the report was in flight. If catching up landed exactly
        // there, leave fresh input pending for the following tick.
        // Require an actual sample between deferrals so consistently
        // slow polling cannot keep skipping every input.
        if (paused && had_samples && sampled_before < c->heard_tick && c->sampled == c->heard_tick
            && (int64_t)c->sampled < due_in && c->sampled - past < c->w.prediction)
            skip_inputs(c, c->sampled + 1u);
    }
    skip_inputs(c, c->heard_tick);
    hold_input(c, due_in);
    for (uint32_t n = 0; (int64_t)c->sampled < due_in && (c->sampled < past || c->sampled - past < c->w.prediction) && n < 16u; n++) {
        sample_input(c);
    }
    early_settled(c, due_in);
}

// Whether its ticks take so long that what it sends after them comes late
static bool runs_long(const purr_client *c)
{
    return !c->mirror && c->ticks_mean * (double)c->tick_rate >= LONG_TICKS;
}

// Inputs are sampled for the time it was as the frame began, and go out once its ticks have run. Where those take
// more than a tick's time, its inputs are late by as much: a machine that's always behind would play on without being heard.
// So there they're sampled and sent first. While it's behind it still keeps them early, by the ones it samples alone
// (note_early): its clock may have been a little late when it fell behind.
static void inputs_first(purr_client *c)
{
    if (!runs_long(c) || settled_finish(c)) return;
    const uint32_t fresh = c->sampled_last = c->sampled;
    const bool had_samples = fresh > c->sampled_from;
    begin_moment(c);
    if (c->catching_up) keep_early(c);
    if (c->consensus) consensus_leave_out(c);
    sample_due(c, fresh, had_samples);
    c->sampled_first = true;
    if (c->consensus) consensus_send_inputs(c);
    else send_client(c, fresh);
    if (c->desc.transport.flush) c->desc.transport.flush(c->desc.transport.self);
}

// A late consensus admission must apply the first live frame before any
// views or normal live sampling, even when playing with input delay.
static void play_through(purr_client *c, const uint32_t minimum)
{
    if (c->mirror) {
        mirror_play(c);
        return;
    }
    if (settled_finish(c)) return;
    const uint32_t sampled_before = c->sampled;
    const bool had_samples = sampled_before > c->sampled_from;
    begin_moment(c);

    // Ticks the server confirmed. One that went as predicted is already in its
    // snapshot, which only needs its hash checked. One that didn't runs on the
    // snapshot before it, and the predicted ones after it are stale; nor did
    // one it ran as if the others had let go (`let_go`), which they hadn't if
    // their inputs stayed, nor one it ran leaving out what's far from its
    // player (`far_from`): that runs once, here. One past what it ran, whose tick its clock hasn't
    // reached, waits for the clock, so ticks run at the match's pace however
    // early their frames come. No more are run than a moment may
    // (catch_up_room): the rest wait for the frames to come, so that seconds
    // of ticks, after a world that took as long to arrive, are no one frame's
    // work.
    bool stale = false;
    bool urgent = false;
    uint32_t stale_count = 0u;
    bool waits = false; // The next tick's frame is there, and its time hasn't come
    bool out_of_room = false; // A complete, due confirmed tick is left for another frame
    int64_t due = due_tick(c);
    if (due < minimum) due = minimum;
    while (!c->need_snapshot && !c->receiving && !c->repair_tick) {
        if (c->consensus && consensus_changes(c)) break; // What its world still has to prepare is the next build's too
        if (c->game->client_state && c->game->prepare_pending && c->game->prepare_pending(world_at(c, c->verified))) {
            // ...so it asks for the server's world after the tick it can't run, once the server ran it: the server
            // answers a repair of the endpoint just past what the client confirmed, and one it had heard of by
            // then could be ticks later, asked for in vain from then on
            if (c->heard_tick > c->verified) c->repair_tick = c->verified + 1u;
            return; // A permitted partial world cannot reproduce hidden preparation inputs.
        }
        const bool preparing = c->preparation != NULL
            || (c->game->prepare_pending && c->game->prepare_pending(world_at(c, c->verified)));
        if (c->prepared_tick != c->verified) {
            purr_event_log_clear(&c->preparation_events);
            c->prepared_tick = c->verified;
        }
        if (!purr_preparation_update(&c->preparation, c->game, world_at(c, c->verified),
                                     c->desc.jobs, &c->preparation_events)) return;
        if (preparing) {
            c->ahead = c->verified;
            predict_from(c, c->verified);
            c->first_tick = c->verified;
            c->verified_view = (double)c->verified;
        }
        const uint32_t tick = c->verified;
        pending_frame *f = &c->frames[tick % c->w.history];
        early_read(c);
        early_fill(c, f, tick);
        if (!frame_complete(c, f, tick)) break;
        if (tick >= c->ahead && (int64_t)tick >= due) {
            waits = true;
            break;
        }
        if (tick >= c->ahead && !room_ahead(c)) {
            out_of_room = true;
            break;
        }
        owe_late(c, tick + 1u);
        if (c->game->client_state && (f->data[8] & FRAME_REPAIR)) {
            c->repair_tick = tick + 1u;
            break;
        }
        const bool matched = tick < c->ahead && tick < c->let_go && tick < c->input_guessed
            && !arrivals_in(c, tick + 1u) && as_predicted(c, f);
        if (tick < c->ahead) {
            if (matched) c->miss_streak = 0u;
            else if (c->miss_streak < 1000u) c->miss_streak++;
        }
        const bool guessed = matched && !stale && !c->stale_pending && world_kept(c, tick + 1u);
        const bool predicted = guessed && tick < c->far_from;
        // A tick run leaving out what's far: it runs once here, whole, and if what's near comes out as predicted, whatever
        // else went another way, the predicted ticks after it stand, with far entities as of `far_since`, which is no more
        // than FAR_STALE_SECONDS old by then
        const bool near_kept = !predicted && !stale && !f->edits_size && can_keep_near(c, tick + 1u);
        bool kept = false;
        if (!predicted && c->ran_now >= c->room.most) {
            out_of_room = true;
            break;
        }
        if (!predicted && c->desc.now_ns) {
            if (c->ran_now == 0) c->began_now = c->desc.now_ns();
            else if (c->ran_now >= c->room.least && c->desc.now_ns() - c->began_now >= c->room.time) {
                out_of_room = true;
                break;
            }
        }
        // An input it sampled came too late: not a tick it sampled none for,
        // as before it had a world, or while it was behind
        const uint8_t parts = f->data[8];
        uint32_t own_size = 0;
        const bool own_was_late = own_late(c, f) && own_input(c, tick, &own_size);
        if (own_was_late) {
            c->late++;
            c->input_spare_until = c->now + EARLY_KEEP;
        }
        bool ok;
        uint64_t hash = 0;
        if (predicted) {
            hash = c->game->client_hash
                ? c->game->client_hash(world_at(c, tick + 1u), purr_player_from_index(c->player))
                : hash_of(c->game, world_at(c, tick + 1u), c->desc.jobs);
            ok = check_endpoint(c, f, frame_hash(f), hash);
            if (ok) ask_filters(c, world_at(c, tick + 1u), tick + 1u);
            // The ticks after it may leave out what wasn't yet in this one, which a filter says yes to now
            if (ok && c->game->filters_turned && c->far_from < c->ahead && world_kept(c, c->ahead)
                && c->game->filters_turned(world_at(c, c->ahead), world_at(c, tick + 1u), purr_player_from_index(c->player))) {
                stale = true;
                stale_count++;
            }
        } else {
            // A tick it had predicted runs again here, with what the server says: a host's profile counts it so, as it
            // does the predicted ones after it (predict_from)
            purr_profile *profile = tick < c->ahead && c->desc.jobs ? c->desc.jobs->profile : NULL;
            const uint64_t rollback_began = purr_profile_now(profile);
            // Ghost updates are unnumbered. They change rows, not heard/sent counters.
            // Keep the entire shard state in both hashes: a handover or a stale base must still refuse.
            const purr_game *game = c->game;
            const bool whole_shard = (parts & FRAME_SHARD) && !game->predict_far && !game->client_hash && c->peers && c->arrivals
                && game->shards->predicted_hash && !stale && !c->stale_pending && !f->edits_size
                && tick + 1u < c->ahead && world_kept(c, tick + 1u);
            const uint64_t predicted_hash = whole_shard ? game->shards->predicted_hash(world_at(c, tick + 1u)) : 0;
            if (near_kept) {
                if (!c->near_kept) c->near_kept = purr_alloc_zeroed(1, c->game->world_size);
                c->game->copy_world(c->near_kept, world_at(c, tick + 1u));
            }
            if (tick < c->ahead && world_kept(c, tick + 1u)) capture_view_correction(c, tick + 1u);
            preserve_view_slot(c, tick + 1u);
            c->game->copy_world(world_at(c, tick + 1u), world_at(c, tick));
            if (tick + 1u == c->skipped_from && c->skipped_from < c->skipped_to) c->skipped_from++;
            if (profile) profile->again = true;
            ok = apply_frame_to(c, world_at(c, tick + 1u), f, true, &hash) > 0;
            if (profile) profile->again = false;
            finish_view_rewrite(c, tick + 1u);
            arrivals_note(c, world_at(c, tick + 1u), tick + 1u);
            if (ok) ask_filters(c, world_at(c, tick + 1u), tick + 1u);
            if (profile) profile_rollback(c, profile, rollback_began);
            if (ok && ((whole_shard && predicted_hash == hash)
                       || (near_kept && keep_near(c, c->near_kept, world_at(c, tick + 1u), tick + 1u)))) {
                if (near_kept) { // The ticks after it stand, run as they were
                    c->far_from = tick + 1u;
                    far_as_new(c, tick + 1u);
                }
                // By its hash alone. What was guessed in the ticks after it hasn't been looked at: none of them goes unrun
                else if (c->input_guessed <= tick) c->input_guessed = tick + 1u;
                // Nor those run as if the others had let go, which can still wait for their turn (rollback_due)
                if (c->let_go <= tick) c->let_go = tick + 1u;
                c->near_skips++;
                c->miss_streak = 0u; // What it predicted came out right
                kept = near_kept;
            } else if (tick + 1u < c->ahead) {
                stale = true;
                stale_count++;
                if (own_was_late || (parts & (FRAME_EVENTS | FRAME_COMMANDS | FRAME_SHARD)) || f->edits_size) urgent = true;
            }
            c->ran_now++;
        }
        if (ok && c->game->client_state && !journal_known(c, f)) ok = false;
        if (!ok) { // It came out otherwise here: it keeps predicting meanwhile
            // Where it sees part of the world that is what something hidden looks like, which a repair puts right
            // and is no fault. Where it has all of it, its world isn't the server's: the world again, as a resync
            if (c->game->client_state) {
                c->repair_tick = tick + 1u;
                keep_own_run(c, world_at(c, tick + 1u), tick + 1u);
                urgent = true; // The repair is asked for against its predicted ticks too (settle_own_run)
                // Its attempt stands where the predicted tick was, with nothing in it marked as left out: what's predicted
                // from there on would run what's far too. Again, from the last tick that came out right
                if (c->game->predict_far && tick < c->ahead) stale = true;
            } else {
                drop_frame(f);
                c->need_snapshot = WORLD_DIFFERS;
                keep_difference(c, tick + 1u);
            }
            if (minimum) return; // A failed admission must not sample local input.
            break;
        }
        if (c->game->tick_client_events) hear_authoritative_events(c, &f->events, tick);
        hear_visibility_tick(c, world_at(c, tick + 1u), world_at(c, tick), f, tick);
        if (c->journal) client_journal(c, tick, f, hash);
        drop_frame(f);
        purr_hearing_confirm(&c->hearing, tick); // What it sent is certain now
        c->verified++;
        if (kept) anew_confirmed(c);
        if (parts & FRAME_SHARD) arrivals_came(c);
        // Catch-up consumes old backlog faster than real time. Present its newest
        // confirmed state so retaining a display interval cannot stall catch-up.
        if (c->catching_up) c->verified_view = (double)c->verified;
        if (c->ahead < c->verified) c->ahead = c->verified;
        skip_inputs(c, c->ahead); // Behind the server: no input was sampled for those ticks
        if (settled_finish(c)) return;
    }
    // Input delay can leave the world behind inputs already sampled. A
    // shorter pause then misses few inputs but leaves more confirmed work
    // than this frame may run: finish that work before making predictions.
    // (Inputs sampled before its ticks ran don't say it kept up)
    const uint32_t reached_before = c->sampled_first ? c->sampled_last : c->sampled;
    if (!c->catching_up && out_of_room && c->heard_tick > reached_before) fall_behind(c);
    // Level with the server once it has run every tick the server said it
    // ran, or the next one's time hasn't come: from there it predicts
    if (!c->need_snapshot && !c->receiving && (c->verified >= c->heard_tick || waits)) {
        if (!c->repair_tick) {
            // A hold at the confirmation frontier can leave playback behind even
            // when prediction stayed ahead. Skip the backlog once confirmation
            // is current, allowing for packet bursts and slower client updates.
            // What a server runs to catch up comes in several packets, the last of them with less than the slack:
            // for a moment after such a skip that goes too, or all that's confirmed would show so much later from then on
            const double behind = (double)c->verified - c->verified_view, least = 1.0 + 2.0 * c->took_before * (double)c->tick_rate;
            if (c->catching_up || behind > least + VERIFIED_VIEW_SLACK * (double)c->tick_rate) c->jumped_at = c->now;
            if (behind > least && c->jumped_at > 0.0 && c->now - c->jumped_at < 0.2) c->verified_view = (double)c->verified;
        }
        c->catching_up = false;
    }
    if (!c->catching_up) {
        clock_back(c);
        if (c->verified >= c->ahead) {
            c->stale_pending = false;
            c->stale_ticks = 0u;
        }
        if (stale && c->ahead > c->verified) {
            if (!c->stale_pending) {
                c->stale_pending = true;
                c->stale_ticks = 0u;
            }
            c->stale_ticks += stale_count;
        }
        if (c->stale_pending && c->ahead > c->verified) {
            if (urgent || c->stale_ticks >= rollback_pace(c) || rollback_due(c)) predict_again(c);
        }
        if (!c->stale_pending) keep_guessing(c);
        keep_early(c);
    }

    if (!c->sampled_first) sample_due(c, sampled_before, had_samples);
    if (c->catching_up) return;
    // If it predicts and isn't behind, the ticks up to its delay short of its inputs, no further than its clock is
    const int64_t due_in = due_input(c);
    const uint32_t reached = (int64_t)c->sampled < due_in ? c->sampled : due_in > 0 ? (uint32_t)due_in : 0u;
    const uint32_t short_of = reached > c->delay ? reached - c->delay : 0u;
    const uint32_t target = short_of > c->ahead ? short_of : c->ahead, before = c->ahead;
    for (uint32_t n = 0; c->predicts && c->ahead < target && n < 16u && room_ahead(c); n++) {
        if (c->game->prepare_pending && c->game->prepare_pending(world_at(c, c->ahead))) break;
        if (finished_at(c, c->ahead)) break;
        predict(c);
    }
    anew_go_on(c, c->ahead - before);
}

// Plays, and adds up how long that takes: it says whether the next update's inputs go first (runs_long)
static void play_timed(purr_client *c, const uint32_t minimum)
{
    const uint64_t began = c->desc.now_ns ? c->desc.now_ns() : 0u;
    play_through(c, minimum);
    c->sampled_first = false;
    if (c->desc.now_ns) c->ticks_took += (double)(c->desc.now_ns() - began) * 1e-9;
}

static void play(purr_client *c)
{
    play_timed(c, 0);
}

// Its input delay (purr_prediction): how many ticks short of the ones it has inputs for it runs.
//
// Predicting, it's the least at which running ticks again fits what a frame can afford, by what that costs in practice, so a
// client whose guesses are right pays nothing for them, and none at all on the server's machine. What one rollback would cost
// now is what the last ones' first ticks cost (rerun_first_cost, or `tick_cost` before any) plus a tick's cost for each of
// the rest, over how far ahead it's been of late and a tick (`lead_mean`, while level with the server); it may take up to a
// frame, never less than the budget nor a 60th of a second (ROLLBACK_FRAMES, ROLLBACK_SECONDS). What rollbacks cost on the
// whole, an update, may take up to the budget (`resim_load`; an update counts for two budgets at most, so one rollback a
// stall made long isn't a load). It takes a tick more when either is over, and one back once both would still hold with a
// tick less, with a share to spare (ROOM_SHARE), for ROOM_SECONDS. With no rollback for QUIET_SECONDS it takes none more and
// takes them back a tick at a time, as what it reckons by may be stale.
//
// Not predicting, it takes a tick more when the clock reached a tick whose frame hasn't come, and a tick less once frames
// have come well before their ticks for a while. Each change takes a round trip to show, so there's one at a time.
static void adjust_delay(purr_client *c)
{
    if (!c->loaded || c->mirror) return; // The server's own machine runs nothing it could delay
    const double budget = resim_budget(c);
    const double frame = (double)c->room.time * 2e-9 * ROLLBACK_FRAMES; // room.time is half the time between updates
    double most = frame > budget ? frame : budget;                      // What one rollback may take
    if (most < ROLLBACK_SECONDS) most = ROLLBACK_SECONDS;
    double rollback = 0.0; // What one would cost now
    double ticks = 1.0;    // ...running this many ticks again
    bool settled = false;  // Its lead is what it's been of late: not a stall's, nor a change's on its way
    if (c->predicts && c->desc.now_ns) {
        // What running ticks again has cost an update, on the whole, over the
        // updates of late: an update that a stall made long is one update
        double since = c->delay_at > 0.0 && c->now > c->delay_at ? c->now - c->delay_at : 0.0;
        if (since > 0.1) since = 0.1;
        c->delay_at = c->now;
        const double spent = c->resim_now < budget * 2.0 ? c->resim_now : budget * 2.0;
        c->resim_load += (spent - c->resim_load) * (since / (since + LOAD_SECONDS));
        c->resim_now = 0.0;
        // How far ahead it's been of late, while level with the server: a
        // server that fell silent for a while, or whose ticks it's still
        // confirming after one did, leaves it further ahead than a rollback
        // is ever about
        const bool level = c->heard_tick <= c->verified + LEVEL_TICKS && c->now - c->last_heard <= 4.0 / c->tick_rate;
        const double lead = (double)(c->ahead - c->verified);
        if (level) c->lead_mean += (lead - c->lead_mean) * (since / (since + LEAD_SECONDS));
        const double apart = lead - c->lead_mean;
        settled = level && apart <= LEAD_SETTLED && apart >= -LEAD_SETTLED;
        const double first = rerun_first_cost(c);
        ticks = c->lead_mean + 1.0;
        rollback = (first > 0.0 ? first : c->tick_cost) + (ticks - 1.0) * c->tick_cost;
        c->rollback_now = rollback;
        c->most_now = most;
    }
    if (c->now < c->delay_hold_until) return;
    int change = 0;
    if (c->predicts) {
        if (!c->desc.now_ns || c->desc.lead == 0u) return; // No clock: the same run on every machine. No lead: nothing to run again
        const bool quiet = c->rerun_at == 0.0 || c->now - c->rerun_at > QUIET_SECONDS;
        // A tick more only for a lead that's settled: a client whose clock jumped
        // ahead while its machine stalled runs far ahead for a moment, and that
        // moment is no reason for a delay that would take seconds to come back
        if (!quiet && settled && (rollback > most || c->resim_load > budget)) change = 1;
        else {
            // With a tick of delay less it's a tick further ahead: a tick more to run again, each time.
            // Where that leaves half of what it may take to spare, the delay is clearly more than it
            // needs, and comes back a tick at a time as fast as changes can show
            const double more = c->resim_load * (ticks + 1.0) / ticks;
            const bool room = quiet || (rollback + c->tick_cost <= most * ROOM_SHARE && more <= budget * ROOM_SHARE);
            const bool spare = quiet || (rollback + c->tick_cost <= most * 0.5 && more <= budget * 0.5);
            if (!room) c->slack_since = c->now;
            else if (spare || c->now - c->slack_since > ROOM_SECONDS) change = -1;
        }
    } else {
        const int64_t due = due_tick(c);
        uint32_t has = 0; // Ticks from `verified` whose frames have come
        while (has < 32u && frame_complete(c, &c->frames[(c->verified + has) % c->w.history], c->verified + has)) has++;
        const bool late = (int64_t)c->verified < due && has == 0;
        const bool early = (int64_t)(c->verified + has) > due + SLACK_TICKS;
        if (late) change = 1;
        else if (early && c->now - c->slack_since > SLACK_SECONDS) change = -1;
        if (!early) c->slack_since = c->now;
    }
    if (change > 0 && c->delay < c->delay_cap) c->delay++;
    else if (change < 0 && c->delay > 0) c->delay--;
    else return;
    if (c->predicts) {
        // What rollbacks have cost is about the lead it had: with a tick of
        // delay more each runs a tick less again, and with one less a tick
        // more, until what they cost from here says otherwise; and the lead
        // itself changes by a tick at once
        c->resim_load *= change > 0 ? (ticks - 1.0) / ticks : (ticks + 1.0) / ticks;
        c->lead_mean += change > 0 ? -1.0 : 1.0;
        if (c->lead_mean < 0.0) c->lead_mean = 0.0;
    }
    c->slack_since = c->now;
    c->delay_hold_until = c->now + (double)c->rtt_ms / 1000.0 + 3.0 / c->tick_rate;
}

static void send_hello(purr_client *c)
{
    uint8_t data[96];
    purr_writer w = {data, sizeof data, 0, false, false};
    header(&w, MSG_HELLO);
    purr_write_u64(&w, c->game->hash);
    purr_write_bytes(&w, purr_game_simulation(c->game), 32);
    purr_write_u32(&w, c->nonce);
    purr_write_u16(&w, said_time(c));
    purr_write_u64(&w, c->desc.cookie);
    purr_write_u8(&w, (c->desc.knew_kick ? HELLO_KNEW_KICK : 0u) | (c->base && !c->mirror ? HELLO_HAS_WORLD : 0u)
                          | (can_start(c) ? HELLO_CAN_START : 0u));
    uint8_t asset_pack[32] = {0};
    if (!c->asset_failed) assets_of(c->game, asset_pack);
    purr_write_bytes(&w, asset_pack, 32);
    purr_write_u16(&w, (uint16_t)limit_of(&c->desc.transport)); // The longest datagram its network carries
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    c->last_hello = c->now;
}

// A packet when there's something new to say (any of it but its times
// differs from the last: a tick verified, a frame or chunk had, a repair asked
// for, an input sampled) or an answer to what arrived, and otherwise one a
// tick: a host that updates many times a tick (a fast display, no vsync)
// sends no more
static void send_client(purr_client *c, const uint32_t fresh)
{
    const purr_game *g = c->game;
    purr_writer w = {c->packet, c->limit, 0, false, false};
    authenticated_header(&w, MSG_CLIENT, c->cookie, c->nonce);
    say_reliable(&w, &c->desc.transport, c->desc.server);
    const purr_event_log *heard = c->desc.events;
    if (g->verified_event && heard && heard->taken && !heard->unconfirmed) w.data[HEADER_TYPE] |= HEADER_CONFIRMED_BIT;
    const uint32_t said_at = w.size;
    purr_write_u16(&w, 0); // When it's said, once it's sent
    purr_write_u16(&w, c->their_time);
    const uint32_t cflags_at = w.size;
    purr_write_u8(&w, 0); // Compact top-level flags, patched once fields are known
    uint8_t cflags = 0;
    // Whether it needs the world, or is taking the one coming, and has one to build it from
    const bool wants = c->need_snapshot || !c->loaded || c->receiving || c->repair_tick;
    const bool has = !c->base_failed && (c->loaded || c->base);
    const bool lacks = c->answered && !c->receiving;
    const bool send_assets = !g->client_state && g->pack_digest && (wants || lacks);
    const uint8_t ext_flags = (uint8_t)((wants ? CLIENT_WANTS_WORLD : 0u) | (wants && has ? CLIENT_HAS_WORLD : 0u)
        | (lacks ? CLIENT_LACKS : 0u) | (wants && can_start(c) ? CLIENT_CAN_START : 0u)
        | (send_assets ? CLIENT_ASSETS : 0u) | (c->repair_tick ? CLIENT_REPAIR : 0u)
        | (c->repair_stream ? CLIENT_REPAIR_STREAM : 0u)
        | (g->client_state && g->tick_own_events && c->journals_whole && c->desc.events && c->desc.events->taken
           ? CLIENT_JOURNALS : 0u));
    if (ext_flags) {
        cflags |= CLIENT_PKT_EXT;
        purr_write_u8(&w, ext_flags);
    }
    if (send_assets) {
        uint8_t asset_pack[32] = {0};
        if (!c->asset_failed) assets_of(c->game, asset_pack);
        purr_write_bytes(&w, asset_pack, 32);
    }
    // The chunks it has of what's being received, or that it has all of the last thing (until echoed)
    if (c->got_number != c->got_seen_number) {
        c->got_seen_number = c->got_number;
        c->got_seen_said = millis16(c->now);
        c->got_sent_number = 0;
        c->got_acked = 0;
    }
    uint32_t chunk_number = 0;
    uint32_t chunk_ack = 0, chunk_words = 0;
    uint64_t chunk_mask[CHUNK_WORDS] = {0};
    const bool send_chunk = c->receiving || (c->got_number && c->got_number != c->got_acked);
    if (c->receiving) {
        chunk_number = c->snapshot_number;
        while (chunk_ack < c->chunk_count && c->chunk_have[chunk_ack]) chunk_ack++;
        for (uint32_t i = 0; i < CHUNK_WORDS * 64u && chunk_ack + 1u + i < c->chunk_count; i++) {
            if (!c->chunk_have[chunk_ack + 1u + i]) continue;
            chunk_mask[i >> 6] |= (uint64_t)1 << (i & 63u);
            chunk_words = (i >> 6) + 1u;
        }
    } else if (send_chunk) {
        chunk_number = c->got_number;
        chunk_ack = UINT32_MAX;
    }
    if (send_chunk) {
        cflags |= CLIENT_PKT_CHUNK;
        purr_write_varint(&w, chunk_number);
        if (chunk_number) purr_write_varint(&w, chunk_ack == UINT32_MAX ? 0u : chunk_ack + 1u);
        if (chunk_number && chunk_ack != UINT32_MAX) {
            purr_write_u8(&w, (uint8_t)chunk_words);
            for (uint32_t i = 0; i < chunk_words; i++) purr_write_u64(&w, chunk_mask[i]);
        }
    }
    // The ticks it has every piece of, of the FRAMES_SAID from the one it's at (which it may have and not have
    // run yet): what the server needn't send again. A download one of them names is acknowledged on its own, below.
    uint64_t frame_mask = 0;
    for (uint32_t i = 0; i < FRAMES_SAID && i < c->w.history; i++) {
        const uint32_t tick = c->verified + i;
        const pending_frame *f = &c->frames[tick % c->w.history];
        if (f->tick == tick && f->data && f->had == f->pieces && !f->invalid) frame_mask |= 1ull << i;
    }
    // The server can store a distinct echo every millisecond. At high
    // update rates an otherwise timely input can outlive its decoding base.
    const bool use_echo = c->echo_valid && c->their_time != 0
        && c->now - c->echo_at < 0.25 && c->rtt_ms + (c->now - c->echo_at) * 1000.0 < SAID_KEPT;
    const bool verified_same = use_echo && c->verified == c->echo_tick;
    if (verified_same) {
        cflags |= CLIENT_PKT_VERIFIED_SAME;
    } else {
        purr_write_varint(&w, c->verified);
    }
    if (frame_mask) {
        c->input_spare_until = c->now + EARLY_KEEP;
        cflags |= CLIENT_PKT_MASK;
        purr_write_varint64(&w, frame_mask);
    }
    const uint32_t read_at = w.size;
    purr_write_u8(&w, c->servers_read); // How many SERVERs it has read, for the server to tell how many are lost
    uint32_t own_bytes = 0;
    if (c->repair_tick) {
        // In what the rest of a CLIENT and a few inputs leave
        const uint32_t kept = CLIENT_PLAYING_MOST + 3u * (g->max_input_bytes + 2u);
        own_bytes = say_own_run(c, &w, !lacks && c->limit > kept ? c->limit - kept : 0u);
    }
    (void)own_bytes; // (The asserts')
    if (lacks) { // Until the world comes
        purr_write_varint(&w, c->answered_number);
        purr_write_varint(&w, c->lacks_size);
        purr_write_bytes(&w, c->lacks, c->lacks_size);
    }
    // The big command or shard message on its way down, in a game with
    // commands or shards: the chunks it has of the lowest one coming, or that
    // it has all of the last (until echoed), as for a world's chunks above
    const download *dl_coming = NULL;
    uint32_t dl_whole = 0;
    bool send_download = false;
    if (g->command || takes_messages(g)) {
        dl_whole = c->download_done;
        for (uint32_t i = 0; i < DOWNLOADS_MOST; i++) {
            const download *d = &c->downloads[i];
            if (!d->number) continue;
            if (download_whole(d)) {
                if (d->number > dl_whole) dl_whole = d->number;
            } else if (!dl_coming || d->number < dl_coming->number) {
                dl_coming = d;
            }
        }
        if (!dl_coming && dl_whole != c->download_seen_whole) {
            c->download_seen_whole = dl_whole;
            c->download_seen_said = millis16(c->now);
            c->download_sent_whole = 0;
        }
        send_download = dl_coming != NULL || (dl_whole && dl_whole != c->download_acked);
        if (send_download) {
            cflags |= CLIENT_PKT_DOWNLOAD;
            if (dl_coming) {
                uint32_t ack;
                uint64_t mask;
                chunks_had(dl_coming->have, dl_coming->chunks, &ack, &mask);
                purr_write_varint(&w, dl_coming->number);
                purr_write_varint(&w, ack + 1u);
                purr_write_u64(&w, mask);
            } else {
                purr_write_varint(&w, dl_whole);
                purr_write_varint(&w, 0);
            }
        }
    }

    // Inputs from the first the server lacks, as many as fit: packed in one
    // bitstream when the game supplies *_bits (and input 0 delta-coded from
    // the server's echoed newest input when fresh), else length-prefixed.
    const bool packed = packed_client_inputs(g);
    const bool deltas = g->read_input && g->write_input_delta;
    uint8_t *previous = c->scratch;
    uint8_t *current = c->scratch + g->input_size;
    uint8_t *delta = current + g->input_size;
    uint32_t first = c->input_ack > c->verified ? c->input_ack : c->verified;
    if (first < c->sampled_from) first = c->sampled_from; // It sampled none for the ticks before (skip_inputs)
    if (first > c->sampled) first = c->sampled;
    // ...and of those, the ones that can still be in time: the server says how long this machine's inputs wait
    // for their ticks (note_wait), so one sampled more ticks ago than that, and spare, has had its tick
    // run whichever datagram brings it.
    if (c->waited_known && c->tick_rate) {
        const double waited = c->waited > 0 ? (double)c->waited * (double)c->tick_rate / WAITS : 0.0;
        const uint32_t spare = c->now < c->input_spare_until ? INPUTS_SPARE : INPUTS_SPARE_QUIET;
        const uint32_t kept = (uint32_t)waited + 1u + spare;
        // A clock advance can make several samples due together. The wait
        // estimate describes retries, not the age of this update's samples.
        if (c->sampled > kept && first < c->sampled - kept) {
            const uint32_t trim = c->sampled - kept < fresh ? c->sampled - kept : fresh;
            if (first < trim) first = trim;
        }
        // Over a reliable connection each goes once. One that went as the connection was lost isn't sent again: its tick
        // runs before a new one is made
        if (c->reliable && c->inputs_gone <= c->sampled && first < c->inputs_gone) first = c->inputs_gone;
    }
    const uint32_t inputs_at = w.size;
    const uint8_t said_flags = cflags; // ...and but for what its inputs add to them
    const uint32_t first_delta = first - c->verified;
    const uint32_t first_bytes = varint_size(first_delta);
    uint8_t input_buf[PURR_NET_MTU];
    uint32_t count = 0;
    if (packed) {
        bool input_delta = false;
        if (first < c->sampled && use_echo && c->echo_has_input_base && c->echo_input_ack > 0) {
            const uint32_t base_tick = c->echo_input_ack - 1u;
            if (base_tick < c->sampled && c->sampled - base_tick < c->w.inputs / 2u) {
                uint32_t base_size = 0;
                const uint8_t *base_own = own_input(c, base_tick, &base_size);
                if (base_own && g->read_input(base_own, base_size, previous)) input_delta = true;
            }
        }
        purr_bits ib = {input_buf, c->limit > w.size ? c->limit - w.size : 0u, 0, false};
        for (uint32_t t = first; t < c->sampled && count < 255u; t++) {
            uint32_t size = 0;
            const uint8_t *own = own_input(c, t, &size);
            if (!own || !g->read_input(own, size, current)) break;
            const purr_bits before_ib = ib;
            if (count == 0 && !input_delta) g->write_input_bits(current, &ib);
            else g->write_input_delta_bits(current, previous, &ib);
            const uint32_t next_count = count + 1u;
            const uint32_t count_bytes = (next_count >= 3u && !(next_count == 3u && input_delta)) ? 1u : 0u;
            const uint32_t ib_bytes = (ib.bit + 7u) / 8u;
            if (ib.overflow || w.size + count_bytes + first_bytes + ib_bytes > c->limit) {
                ib = before_ib;
                break;
            }
            uint8_t *swap = previous;
            previous = current;
            current = swap;
            count++;
        }
        if (count > 0) {
            if (input_delta) cflags |= CLIENT_PKT_INPUT_DELTA;
            if (count == 3u && input_delta) {
                // code 0 with CLIENT_PKT_INPUT_DELTA encodes 3 inputs inline
            } else if (count < 3u) {
                cflags |= (uint8_t)(count << CLIENT_PKT_INPUTS_SHIFT);
            } else {
                cflags |= (uint8_t)(3u << CLIENT_PKT_INPUTS_SHIFT);
                purr_write_u8(&w, (uint8_t)count);
            }
            purr_write_varint(&w, first_delta);
            assert(lacks || w.size - own_bytes <= CLIENT_PLAYING_MOST);
            const uint32_t ib_bytes = purr_bits_end(&ib);
            purr_write_bytes(&w, input_buf, ib_bytes);
        } else {
            assert(lacks || w.size - own_bytes <= CLIENT_PLAYING_MOST);
        }
    } else {
        purr_writer iw = {input_buf, c->limit > w.size ? c->limit - w.size : 0u, 0, false, false};
        for (uint32_t t = first; t < c->sampled && count < 255u; t++) {
            uint32_t size = 0;
            const uint8_t *own = own_input(c, t, &size);
            if (!own) break;
            if (deltas) {
                if (!g->read_input(own, size, current)) break;
                if (count > 0) {
                    size = g->write_input_delta(current, previous, delta, g->max_input_bytes);
                    own = delta;
                }
                uint8_t *swap = previous;
                previous = current;
                current = swap;
            }
            const uint32_t next_count = count + 1u;
            const uint32_t count_bytes = next_count >= 3u ? 1u : 0u;
            if (size == 0 || w.size + count_bytes + first_bytes + iw.size + varint_size(size) + size > c->limit) break;
            purr_write_varint(&iw, size);
            purr_write_bytes(&iw, own, size);
            count++;
        }
        if (count > 0) {
            if (count < 3u) {
                cflags |= (uint8_t)(count << CLIENT_PKT_INPUTS_SHIFT);
            } else {
                cflags |= (uint8_t)(3u << CLIENT_PKT_INPUTS_SHIFT);
                purr_write_u8(&w, (uint8_t)count);
            }
            purr_write_varint(&w, first_delta);
            assert(lacks || w.size - own_bytes <= CLIENT_PLAYING_MOST);
            purr_write_bytes(&w, iw.data, iw.size);
        } else {
            assert(lacks || w.size - own_bytes <= CLIENT_PLAYING_MOST);
        }
    }
    c->packet[cflags_at] = cflags;
    // A tick's time, less a little for the clock's rounding: a host updating
    // once a tick sends every update. What it says is new but for its times and how many SERVERs it read, which
    // goes once a tick: answering every SERVER for it had the server answer that, and so on, an update each.
    const double every = c->tick_rate ? 0.99 / (double)c->tick_rate : 0.0;
    uint8_t *last = c->packet + PURR_NET_MTU;
    // (Where each input goes once, one with none is compared with what the last said beside its inputs)
    const bool once = c->reliable && !count;
    const uint32_t end = once ? inputs_at : w.size;
    const bool same = (once ? inputs_at == c->client_sent_inputs_at && said_flags == c->client_sent_flags
                            : w.size == c->client_sent_size && first == c->client_sent_first && cflags == last[cflags_at])
                   && read_at == c->client_sent_read_at && !w.overflow && c->verified == c->client_sent_verified
                   && memcmp(c->packet + cflags_at + 1u, last + cflags_at + 1u, read_at - cflags_at - 1u) == 0
                   && memcmp(c->packet + read_at + 1u, last + read_at + 1u, end - read_at - 1u) == 0;
    if (same && !c->heard_since_sent && c->now - c->client_sent < every) return;
    const uint16_t said_val = said_time(c);
    purr_writer said = {c->packet + said_at, 2u, 0, false, false};
    purr_write_u16(&said, said_val);
    if (send_chunk && !c->receiving && c->got_number && c->got_sent_number != c->got_number
        && said_val != c->got_seen_said) {
        c->got_sent_number = c->got_number;
        c->got_sent_said = said_val;
    }
    if (send_download && !dl_coming && dl_whole && c->download_sent_whole != dl_whole
        && said_val != c->download_seen_said) {
        c->download_sent_whole = dl_whole;
        c->download_sent_said = said_val;
    }
    memcpy(last, c->packet, w.size);
    c->client_sent_size = w.size;
    c->client_sent_read_at = read_at;
    c->client_sent_verified = c->verified;
    c->client_sent_first = first;
    c->client_sent_inputs_at = inputs_at;
    c->client_sent_flags = said_flags;
    c->inputs_gone = first + count;
    c->client_sent = c->now;
    c->heard_since_sent = false;
    send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
}

// Confirmation comes from a verified world, rather than packet receipt, so
// intent survives a host disappearing before its tick has been verified.
// The last pending command's sequence in `channel`, or the verified world's
// if none is pending there: what the next takes its sequence after. For
// unordered commands, the highest id of either.
static uint32_t last_sequence(const purr_client *c, const uint32_t channel)
{
    const purr_player_id player = purr_player_from_index(c->player);
    uint32_t last = c->game->command_sequence(world_at(c, c->verified), player, channel);
    for (uint32_t i = 0; i < c->commands.count; i++) {
        const pending_command *cmd = &c->commands.items[i];
        if (cmd->channel == channel && cmd->sequence > last) last = cmd->sequence;
    }
    return last;
}

static void confirm_commands(purr_client *c)
{
    const purr_game *g = c->game;
    if (!c->loaded || !g->command_sequence) return;
    const void *world = world_at(c, c->verified);
    const purr_player_id player = purr_player_from_index(c->player);
    for (uint32_t i = 0; i < c->commands.count; i++) {
        const pending_command *cmd = &c->commands.items[i];
        if (!command_done(g, world, player, cmd->channel, cmd->sequence)) continue;
        if (c->upload_number && cmd->channel == c->upload_channel && cmd->sequence == c->upload_sequence) stop_upload_client(c);
        remove_command(&c->commands, i--);
    }
    if (c->commands_rebase) {
        // The next host can have verified less than this sender. Retained
        // intent starts contiguously in that selected authoritative world,
        // channel by channel, and a big one goes up to the new host again.
        stop_upload_client(c);
        for (uint32_t i = 0; i < c->commands.count; i++) {
            pending_command *cmd = &c->commands.items[i];
            uint32_t previous = g->command_sequence(world, player, cmd->channel);
            for (uint32_t k = 0; k < i; k++) {
                const pending_command *before = &c->commands.items[k];
                if (before->channel == cmd->channel && before->sequence > previous) previous = before->sequence;
            }
            if (previous == UINT32_MAX) {
                remove_command(&c->commands, i--);
                continue;
            }
            cmd->sequence = previous + 1u;
            cmd->sent = 0;
            cmd->uploaded = false;
            cmd->published = 0;
        }
        c->commands_rebase = false;
    }
}

bool purr_client_send_command(purr_client *c, const uint8_t *data, const uint32_t size)
{
    if (!c || c->watches || c->state != PURR_SESSION_CONNECTED || !c->loaded || c->commands_need_world
        || !data || !size || size > PURR_COMMAND_LIMIT
        || !c->game->check_command || !c->game->command_sequence || !c->game->command) return false;
    confirm_commands(c);
    uint32_t channel = 0;
    if (!c->game->check_command(data, size, &channel)) return false;
    if (c->consensus && (channel || size > consensus_inline(c))) {
        snprintf(c->message, sizeof c->message, "A command of %u bytes on channel %u can't be sent: a Consensus room takes "
                 "ordered commands of up to %u bytes on the default channel. Send a smaller one, or use Player Hosted.",
                 (unsigned)size, (unsigned)channel, (unsigned)consensus_inline(c));
        go_offline(c, PURR_DISCONNECT_FAILED);
        return false;
    }
    if (channel == PURR_COMMAND_UNORDERED ? !c->game->command_applied : channel >= purr_game_command_channels(c->game)) return false;
    if (channel_count(&c->commands, channel) >= PURR_COMMAND_PENDING) return false;
    const uint32_t previous = last_sequence(c, channel);
    return previous != UINT32_MAX && append_command(&c->commands, channel, previous + 1u, data, size);
}

// Chunks of the big command on its way up: the first pending one the server
// doesn't have whole, paced (COMMAND_CHUNKS_PER_UPDATE), each again once it
// should have been acknowledged (on_server). The next starts once this one's
// download has a number, which the server says until the next upload.
static void send_upload(purr_client *c)
{
    if (!c->upload_number) {
        for (uint32_t i = 0; i < c->commands.count; i++) {
            const pending_command *cmd = &c->commands.items[i];
            if (cmd->size <= command_whole(c->limit) || cmd->uploaded) continue;
            c->upload_sent = calloc(chunks_of(cmd->size, c->part), sizeof *c->upload_sent);
            if (!c->upload_sent) return;
            c->upload_number = ++c->upload_count;
            c->upload_channel = cmd->channel;
            c->upload_sequence = cmd->sequence;
            c->upload_chunks = chunks_of(cmd->size, c->part);
            c->upload_ack = 0;
            c->upload_mask = 0;
            break;
        }
        if (!c->upload_number) return;
    }
    const pending_command *cmd = NULL;
    for (uint32_t i = 0; i < c->commands.count; i++) {
        const pending_command *each = &c->commands.items[i];
        if (each->channel == c->upload_channel && each->sequence == c->upload_sequence) cmd = each;
    }
    if (!cmd) {
        stop_upload_client(c);
        return;
    }
    if (cmd->uploaded) return; // Whole at the server: waiting to be told its download's number
    const double again = resend_after(c->rtt_ms, c->reliable);
    uint32_t sent = 0;
    for (uint32_t i = c->upload_ack; i < c->upload_chunks && sent < COMMAND_CHUNKS_PER_UPDATE; i++) {
        if (i > c->upload_ack && i - c->upload_ack <= 64u && (c->upload_mask >> (i - c->upload_ack - 1u) & 1u)) continue;
        if (c->upload_sent[i] > 0.0 && c->now - c->upload_sent[i] < again) continue;
        const uint32_t from = i * c->part;
        const uint32_t size = cmd->size - from < c->part ? cmd->size - from : c->part;
        purr_writer w = {c->packet, c->limit, 0, false, false};
        authenticated_header(&w, MSG_UPLOAD, c->cookie, c->nonce);
        purr_write_varint(&w, c->upload_number);
        purr_write_varint(&w, cmd->sequence);
        purr_write_varint(&w, cmd->size);
        purr_write_varint(&w, i);
        purr_write_u16(&w, (uint16_t)size);
        purr_write_bytes(&w, cmd->data + from, size);
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
        c->upload_sent[i] = c->now > 0 ? c->now : 1e-9;
        sent++;
    }
}

static void send_commands(purr_client *c)
{
    if (c->state != PURR_SESSION_CONNECTED || !c->loaded || c->commands_need_world) return;
    confirm_commands(c);
    uint32_t sent = 0;
    const double again = resend_after(c->rtt_ms, c->reliable);
    for (uint32_t i = 0; i < c->commands.count && sent < PACKETS_PER_UPDATE; i++) {
        pending_command *cmd = &c->commands.items[i];
        if (cmd->size > command_whole(c->limit) || (cmd->sent > 0 && c->now - cmd->sent < again)) continue;
        purr_writer w = {c->packet, c->limit, 0, false, false};
        authenticated_header(&w, MSG_COMMAND, c->cookie, c->nonce);
        purr_write_varint(&w, cmd->sequence);
        purr_write_varint(&w, cmd->size);
        purr_write_bytes(&w, cmd->data, cmd->size);
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
        cmd->sent = c->now > 0 ? c->now : 1e-9;
        sent++;
    }
    send_upload(c);
}

#include "session_consensus.h"

// A server's name into `out`, cut where a character starts
static void copy_name(char out[PURR_SERVER_NAME_BYTES], const char *name)
{
    snprintf(out, PURR_SERVER_NAME_BYTES, "%s", name);
    const size_t n = strlen(out);
    if (strlen(name) == n) return;
    size_t lead = n; // Cut: the last character, if its bytes didn't all fit, goes
    while (lead > 0 && ((unsigned char)out[lead - 1] & 0xC0u) == 0x80u) lead--;
    if (lead == 0 || (unsigned char)out[lead - 1] < 0xC0u) return;
    const unsigned char first = (unsigned char)out[lead - 1];
    const size_t length = first >= 0xF0u ? 4u : first >= 0xE0u ? 3u : 2u;
    if (n - (lead - 1) < length) out[lead - 1] = '\0';
}

// `c`'s server_name: `given` where it says one, else the address where it names a place to a person
static void name_server(purr_client *c, const char *given, const purr_address server)
{
    c->server_name[0] = '\0';
    if (given && given[0]) copy_name(c->server_name, given);
    else if (server.kind == PURR_ADDRESS_IPV4 || (server.kind == PURR_ADDRESS_ROOM && server.host & PURR_ROOM_CODE_BIT)) {
        purr_address_format(server, c->server_name, PURR_SERVER_NAME_BYTES);
        char *player = strstr(c->server_name, ", player"); // A room by its code: which player it is is no place
        if (player) *player = '\0';
    }
}

static purr_client *create_client(const purr_client_desc *desc, const double now, const bool consensus)
{
    if (!desc || !desc->game || purr_game_players(desc->game) > PURR_PLAYERS_MOST
        || (desc->game->uses_finish && !desc->game->ended)
        || !frame_capacity(desc->game) || (desc->game->client_state
        && (!desc->game->load_client_state || !desc->game->client_hash
            || (desc->game->command && !desc->game->command_runs)
            || (desc->game->tick_client_events && !desc->game->check_client_events)))) return NULL;
    if (desc->transport.send && !input_goes(desc->game, &desc->transport)) return NULL;
    purr_client *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->desc = *desc;
    static uint64_t made; // By any thread
    c->made = __atomic_add_fetch(&made, 1u, __ATOMIC_RELAXED);
    name_server(c, NULL, desc->server); // (A session's join may name it otherwise)
    c->game = desc->game;
    if (consensus) consensus_init(c);
    const purr_game *g = c->game;
    c->players = purr_game_players(g);
    c->limit = limit_of(&desc->transport);
    c->part = c->limit - PART_ROOM;
    c->state = PURR_SESSION_CONNECTING;
    c->created = now;
    c->now = now;
    c->last_heard = now;
    c->last_hello = -1.0;
    c->nonce = (uint32_t)(purr_hash(&c, sizeof c) ^ purr_hash(&now, sizeof now)) | 1u;
    c->ring = FIRST_RING;
    c->journals_whole = true;
    c->journals_needed = JOURNALS_ALIKE;
    c->let_go = c->input_guessed = c->far_from = c->far_carry = UINT32_MAX;
    c->worlds = calloc(c->ring, sizeof *c->worlds);
    for (uint32_t i = 0; c->worlds && i < c->ring; i++) c->worlds[i] = calloc(1, g->world_size);
    c->input = calloc(1, (size_t)g->input_size + 1u);
    c->scratch = calloc(1, scratch_size(g));
    c->packet = malloc(consensus ? CONSENSUS_FRAME : 2u * PURR_NET_MTU);
    bool worlds = c->worlds != NULL;
    for (uint32_t i = 0; worlds && i < c->ring; i++) worlds = c->worlds[i] != NULL;
    if (!worlds || !c->input || !c->scratch || !c->packet) {
        purr_client_destroy(c);
        return NULL;
    }
    if (desc->base) { // Kept as it is now: the server's hashes say what it lacks
        c->base = calloc(1, g->world_size);
        if (c->base) g->copy_world(c->base, desc->base);
        // ...and once more for what its local handlers hear of the world that comes: the one above
        // goes when a world built from it comes out wrong. Without it, every entity is heard.
        if (desc->events && g->hear_arrived) c->had = calloc(1, g->world_size);
        if (c->had) g->copy_world(c->had, desc->base);
    }
    return c;
}

purr_client *purr_client_create(const purr_client_desc *desc, const double now)
{
    return create_client(desc, now, false);
}

void purr_client_destroy(purr_client *c)
{
    if (!c) return;
    purr_preparation_free(c->preparation);
    c->preparation = NULL;
    purr_event_log_free(&c->preparation_events);
    free(c->prepared_reported);
    // One that gave up by itself says so too where the server would wait for the network's word, whose connection lives
    const bool gave_up = c->desc.transport.says_lost && (c->reason == PURR_DISCONNECT_TIMED_OUT || c->reason == PURR_DISCONNECT_FAILED);
    if (!c->consensus && (c->state != PURR_SESSION_OFFLINE || gave_up) && c->welcomed && c->desc.transport.send) {
        uint8_t data[16];
        purr_writer w = {data, sizeof data, 0, false, false};
        authenticated_header(&w, MSG_BYE, c->cookie, c->nonce);
        send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    }
    if (c->desc.transport.close) c->desc.transport.close(c->desc.transport.self);
    stop_receiving(c);
    free(c->early_chunks);
    discard_view_correction(c);
    forget_born(c);
    free_view_correction_spares(c);
    purr_hearing_free(&c->hearing);
    purr_event_log_free(&c->start_heard);
    drop_base(c);
    drop_had(c);
    drop_taken(c);
    drop_differences(c);
    free(c->handover_bytes);
    free_handover(&c->handover);
    free_commands(&c->commands);
    share_free(&c->share);
    for (uint32_t i = 0; c->seats && i < CONSENSUS_PLAYERS; i++) share_free(&c->seats[i]);
    free(c->seats);
    stop_upload_client(c);
    free_downloads(c);
    for (uint32_t i = 0; c->frames && i < c->w.history; i++) drop_frame(&c->frames[i]);
    free(c->frames);
    free(c->input_tick);
    free(c->input_size);
    for (uint32_t i = 0; c->worlds && i < c->ring; i++) {
        free_world(c->game, c->worlds[i]);
        free(c->worlds[i]);
    }
    free(c->worlds);
    anew_free(c);
    free_world(c->game, c->near_kept);
    free(c->near_kept);
    free_world(c->game, c->replay_work);
    free(c->replay_work);
    free(c->inputs);
    free(c->input);
    free(c->owed);
    free(c->presses);
    free(c->scratch);
    free(c->packet);
    if (c->consensus) {
        consensus_missed_free(c);
        purr_preparation_free(c->consensus->preparation);
        free_world(c->game, c->consensus->replay);
        free(c->consensus->replay);
        free_world(c->game, c->consensus->retained);
        free(c->consensus->retained);
        consensus_world_free(c->game, &c->consensus->claim);
        free(c->consensus->snapshot.bytes);
        free(c->consensus->said);
        free(c->consensus->heard);
        free(c->consensus->first.data);
        free(c->consensus->pieces);
        free(c->consensus->past);
        consensus_early_free(c->consensus);
        consensus_edits_free(c->consensus);
        free(c->consensus);
    }
    early_free(c);
    arrivals_free(c);
    free(c);
}

static void report_prepared(purr_client *c);

// The confirmed presentation time goes on by the time that passed, and stops at the latest confirmed tick, which a
// late packet makes it do: from then on it's that much later than it need be. So what stands ready in every frame for
// a while is made up, all but VERIFIED_SPARE_KEEP, by a clock a little faster: nobody sees everyone jump.
static void advance_verified_view(purr_client *c, const double seconds)
{
    const double ready = (double)c->verified - c->verified_view; // As the last frame was shown
    double passed = seconds * (double)c->tick_rate;
    if (ready <= VERIFIED_SPARE_KEEP) {
        c->verified_spend = c->verified_spare_for = 0.0; // None to spare: the stretch starts here
    } else if (c->verified_spend > 0.0) {
        const double most = passed * VERIFIED_SPEND;
        const double spend = c->verified_spend < most ? c->verified_spend : most;
        c->verified_spend -= spend;
        passed += spend;
    } else {
        if (c->verified_spare_for <= 0.0 || ready < c->verified_spare) c->verified_spare = ready;
        c->verified_spare_for += seconds;
        if (c->verified_spare_for >= VERIFIED_SPARE_SECONDS) {
            c->verified_spend = c->verified_spare - VERIFIED_SPARE_KEEP;
            c->verified_spare_for = 0.0;
        }
    }
    c->verified_due = c->verified_view + passed;
    c->verified_view = c->verified_due < (double)c->verified ? c->verified_due : (double)c->verified;
}

// ...and once the update has taken in the ticks that came: a slow frame's own came during it, so its time counts,
// where stopping at the tick confirmed before them would leave the view later by it for good.
static void settle_verified_view(purr_client *c)
{
    if (c->mirror) { // On the server's own machine a tick is confirmed as it runs (purr_client_view)
        c->verified_view = (double)c->verified;
    } else if (c->verified_due > c->verified_view) {
        c->verified_view = c->verified_due < (double)c->verified ? c->verified_due : (double)c->verified;
    }
    c->verified_due = c->verified_view;
}

// An update of the server's own machine where nobody plays on it (purr_session_play): its worlds are the server's as they
// come, by the server's clock, and it goes when the match is over for everyone
static void watch_server(purr_client *c)
{
    const purr_server *s = c->mirror;
    c->last_heard = c->now;
    if (!c->loaded) { // As a WELCOME has it on the server's machine (on_welcome), with no player in it
        if (!client_windows(c, s->desc.tick_rate)) return;
        c->tick_rate = s->desc.tick_rate;
        c->guess = guess_ticks(c->desc.guess_seconds, c->tick_rate);
        c->server_tick = c->snapshot_tick = s->tick;
        c->snapshot_kind = SEND_WORLD;
        load_snapshot(c);
        if (!c->loaded) return; // Not enough memory for it now
    }
    mirror_level(c);
    if (!s->flying) {
        c->heard_tick = c->server_tick = s->tick;
        c->clock_base = s->clock_base;
        c->clock_start = s->started ? s->clock_start : c->now; // The match's clock runs from its first player on
    }
    settle_verified_view(c);
    if (s->over) go_offline(c, PURR_DISCONNECT_ENDED);
}

// An update up to where its ticks run: what came, and its inputs where those go first. False where it's over by then
static bool begin_client(purr_client *c, const double now)
{
    c->sampled_first = false;
    if (c->loaded && now > c->now) advance_verified_view(c, now - c->now);
    // A clock with time to lose (keep_early) loses a share of what passed
    c->early_frames[c->early_frame_count++ % EARLY_FRAMES] = now;
    if (c->clock_slow > 0.0 && now > c->now) {
        const double most = (now - c->now) * (c->clock_recover ? CLOCK_RECOVER : CLOCK_SLOW);
        const double lose = c->clock_slow < most ? c->clock_slow : most;
        c->clock_start += lose;
        c->clock_slow -= lose;
    }
    c->last_heard += purr_stood_still(c->now, now);
    if (now != c->now) {
        const double since = now > c->now ? now - c->now : 0.0;
        c->ticks_mean += (c->ticks_took - c->ticks_mean) * (since / (since + LONG_SECONDS));
        c->ticks_took = 0.0;
    }
    c->now = now;
    c->updates++;
    if (c->state == PURR_SESSION_OFFLINE) return false;
    if (c->watches) {
        watch_server(c);
        return false;
    }
    if (c->consensus) {
        consensus_update(c);
        if (c->state == PURR_SESSION_CONNECTED && !c->consensus->finished) report_prepared(c);
        return false;
    }
    client_receive(c);
    if (c->state == PURR_SESSION_OFFLINE) return false;
    c->reliable = c->far_reliable && purr_transport_reliable(&c->desc.transport, c->desc.server);
    if (c->receiving && c->snapshot_kind == SEND_HASHES && c->chunks_had == c->chunk_count) answer_hashes(c);
    if (c->receiving && c->snapshot_kind == SEND_CLIENT_HASHES && c->chunks_had == c->chunk_count) answer_client_hashes(c);
    const bool slow_start = c->desc.server.kind == PURR_ADDRESS_ROOM || c->desc.server.kind == PURR_ADDRESS_NETWORK;
    const double timeout = timeout_of(c->desc.game, c->desc.timeout);
    const double slow = c->patience > ROOM_TIMEOUT ? c->patience : ROOM_TIMEOUT;
    const double patience = !c->welcomed && slow_start && timeout < slow ? slow : timeout;
    const bool watched = c->desc.transport.says_lost && c->state == PURR_SESSION_CONNECTED;
    if (!watched && now - c->last_heard > patience) {
        say_unanswered(c, patience);
        go_offline(c, PURR_DISCONNECT_TIMED_OUT);
        return false;
    }
    // A server says goodbye in every update once this player has the match's last tick, and is gone soon after: where all
    // of those were lost, its silence says it
    if (c->loaded && now - c->last_heard > ENDING_WAIT && finished_at(c, c->verified)) {
        go_offline(c, PURR_DISCONNECT_ENDED);
        return false;
    }
    // Nothing came after the server's welcome: it let go of this player before it wrote back, as of one whose game stood
    // still loading its level, and answers nothing but another hello
    if (c->welcomed && !c->loaded && !c->chunks_had && now - c->last_heard > HELLO_TIMEOUT) c->welcomed = false;
    if (!c->welcomed) {
        if (now - c->last_hello >= HELLO_EVERY) send_hello(c);
        return false;
    }
    if (c->loaded) inputs_first(c);
    return true;
}

static void run_client(purr_client *c, const double now)
{
    const bool begun = c->begun && now == c->now && c->state != PURR_SESSION_OFFLINE;
    c->begun = false;
    if (!begun && !begin_client(c, now)) return;
    const uint32_t fresh = c->sampled;
    if (c->loaded) play(c);
    if (c->loaded) settle_verified_view(c);
    send_client(c, fresh);
    send_commands(c);
    if (c->loaded && c->state == PURR_SESSION_CONNECTED) say_packet_types(c);
    adjust_delay(c);
    if (c->state == PURR_SESSION_CONNECTED) report_prepared(c);
}

static void report_prepared(purr_client *c)
{
    const purr_game *g = c->game;
    if (!c->loaded || !g->prepared_scene || !g->prepared_command) return;
    const void *world = world_at(c, c->verified);
    for (uint32_t i = 0; i < c->prepared_count;) {
        bool alive = false;
        for (uint32_t ordinal = 0;; ordinal++) {
            const purr_entity scene = g->prepared_scene(world, ordinal);
            if (purr_entity_is_null(scene)) break;
            if (purr_entity_equal(scene, c->prepared_reported[i])) { alive = true; break; }
            if (ordinal == UINT32_MAX) break;
        }
        if (alive) i++;
        else c->prepared_reported[i] = c->prepared_reported[--c->prepared_count];
    }
    uint32_t sent = 0;
    for (uint32_t ordinal = 0;; ordinal++) {
        const purr_entity scene = g->prepared_scene(world, ordinal);
        if (purr_entity_is_null(scene)) break;
        bool known = false;
        for (uint32_t i = 0; i < c->prepared_count; i++)
            known |= purr_entity_equal(c->prepared_reported[i], scene);
        if (!known) {
            uint8_t bytes[PURR_COMMAND_BYTES];
            const uint32_t size = g->prepared_command(scene, bytes, sizeof bytes);
            if (!size || !purr_client_send_command(c, bytes, size)) break;
            if (c->prepared_count == c->prepared_room) {
                if (c->prepared_room > UINT32_MAX - 16u) purr_out_of_memory();
                const size_t old_size = (size_t)c->prepared_room * sizeof *c->prepared_reported;
                c->prepared_room += 16u;
                if ((uint64_t)c->prepared_room * sizeof *c->prepared_reported > SIZE_MAX) purr_out_of_memory();
                c->prepared_reported = purr_realloc(c->prepared_reported, old_size,
                                                    (size_t)c->prepared_room * sizeof *c->prepared_reported);
            }
            c->prepared_reported[c->prepared_count++] = scene;
            if (++sent == 16u) break;
        }
        if (ordinal == UINT32_MAX) break;
    }
}

// How far ahead of what's confirmed it runs, on the whole: from one update to the next that goes a tick up and down
static void note_ahead(purr_client *c)
{
    if (!c->loaded || c->state != PURR_SESSION_CONNECTED) {
        c->ahead_at = 0.0;
        return;
    }
    const double ahead = (double)(c->ahead - c->verified);
    const double since = c->now - c->ahead_at;
    if (c->ahead_at <= 0.0) c->ahead_mean = ahead;
    else if (since > 0.0) c->ahead_mean += (ahead - c->ahead_mean) * (since / (since + LEAD_SECONDS));
    c->ahead_at = c->now;
}

// How far the join is, 0 to 1, as things are now
static float joined_part(const purr_client *c)
{
    if (c->consensus) return consensus_joined_part(c);
    return c->receiving && c->chunk_count ? (float)c->chunks_had / (float)c->chunk_count : 0.0f;
}

static void follow_join(purr_client *c)
{
    if (c->state == PURR_SESSION_CONNECTED) c->join_progress = 1.0f;
    if (c->state != PURR_SESSION_CONNECTING) return;
    const float part = joined_part(c);
    if (part > c->join_progress) c->join_progress = part < JOINING_MOST ? part : JOINING_MOST;
}

static void update_client(purr_client *c, const double now)
{
    run_client(c, now);
    follow_join(c);
}

void purr_client_update(purr_client *c, const double now)
{
    update_client(c, now);
    note_ahead(c);
    if (!arrivals_together(c)) finish_view_correction(c);
}

float purr_client_ease_seconds(const purr_client *c)
{
    if (c->ahead_at <= 0.0 || c->tick_rate == 0u) return (float)EASE_MOST;
    const double half = c->ahead_mean / (double)c->tick_rate * 0.6931471805599453;
    return (float)(half < EASE_MOST ? half : EASE_MOST);
}

void purr_client_add_traffic(const purr_client *c, uint64_t *sent, uint64_t *received)
{
    *sent += c->traffic.sent;
    *received += c->traffic.received;
}

purr_client_status purr_client_status_of(const purr_client *c)
{
    purr_client_status status = {
        .state = c->state,
        .join_progress = c->join_progress,
        .reason = c->reason,
        .player = c->welcomed ? purr_player_from_index(c->player) : (purr_player_id){0},
        .ping_ms = c->ping_ms,
        .answer_ms = c->rtt_ms,
        .verified_tick = c->verified,
        .predicted_tick = c->ahead,
        .server_tick = c->heard_tick,
        .delay_ticks = c->delay,
        .rollback_ms = (float)(c->rollback_now * 1000.0),
        .rollback_most_ms = (float)(c->most_now * 1000.0),
        .resim_ms = (float)(c->resim_load * 1000.0),
        .rollback_pace = c->loaded ? rollback_pace(c) : 0u,
        .early_ms = c->waited_known ? (float)((double)c->waited * 1000.0 / WAITS) : 0.0f,
        .late_ticks = c->late,
        .inputs_late = c->consensus && c->consensus->out_of_reach,
        .again_ticks = c->again,
        .run_ticks = c->ran,
        .ahead_ticks = c->ran_ahead,
        .resyncs = c->resyncs,
        .world_resends = c->world_resends,
        .repairs = c->repairs,
        .near_kept = c->near_skips,
        .world_bytes = c->world_bytes,
        .cookie = c->cookie,
    };
    memcpy(status.message, c->message, sizeof status.message);
    return status;
}

uint32_t purr_client_missed_events(purr_client *c)
{
    const uint32_t missed = c->events_missed;
    c->events_missed = 0;
    return missed;
}

const void *purr_client_world(const purr_client *c)
{
    return c->loaded ? world_at(c, c->ahead) : NULL;
}

const void *purr_client_verified_world(const purr_client *c)
{
    return c->loaded ? world_at(c, c->verified) : NULL;
}

// The world of `tick` as views draw it. What's far from this machine's player is drawn from the confirmed worlds, at the
// moment they're shown, by the tag that only predicted worlds have. A client with no tick past the last one confirmed (a
// round trip shorter than a tick has it so once a tick) would draw a confirmed world, with everything as of the present:
// what's far would jump there for a frame, and back. So it draws a copy of that world, tagged as a predicted tick's is.
static const void *drawn_world(const purr_client *client, const uint32_t tick)
{
    purr_client *c = (purr_client *)(uintptr_t)client; // It keeps the copy, for the update's other views
    const purr_game *g = c->game;
    if (!g->predict_far || !c->predicts || tick > c->verified || c->player < 0) return world_at(c, tick);
    if (!c->far_drawn) c->far_drawn = purr_alloc_zeroed(1, g->world_size);
    if (c->far_drawn_update != c->updates || c->far_drawn_tick != tick) {
        g->copy_world(c->far_drawn, world_at(c, tick));
        if (tick == c->verified) ask_filters(c, world_at(c, tick), tick);
        if (g->share_filters) g->share_filters(c->far_drawn, world_at(c, tick));
        g->predict_far(c->far_drawn, purr_player_from_index(c->player), NULL);
        c->far_drawn_update = c->updates;
        c->far_drawn_tick = tick;
    }
    return c->far_drawn;
}

purr_view_worlds purr_client_view(const purr_client *c)
{
    const void *preparation = purr_preparation_view(c->mirror ? c->mirror->preparation : c->preparation);
    if (preparation) return (purr_view_worlds){.current = preparation, .previous = preparation, .alpha = 1.0f,
        .verified = c->loaded ? world_at(c, c->verified) : NULL, .verified_alpha = 1.0f, .verified_tick = c->verified};
    if (!c->loaded) return (purr_view_worlds){0};
    // How many ticks into the match this moment is, by the client's clock,
    // less its input delay: the latest tick it ran is at most one of them
    // behind. Where its server's ticks run beside the frame, the moment is
    // the frame before's (purr_session_view), whose ticks have all ended.
    const double now = c->view_behind && c->view_now < c->now ? c->view_now : c->now;
    const double at = (double)c->clock_base + (now - c->clock_start) * (double)c->tick_rate - (double)c->delay;
    uint32_t ahead = c->ahead;
    double verified_view = c->verified_view;
    if (c->view_behind) {
        // The frame before's moment can be ticks before the latest one, where an update ran several: it's
        // between the two ticks around it, as far back as the ring still has both, and what's shown as
        // confirmed is no later than it
        const uint32_t kept = c->ahead + 2u > c->ring ? c->ahead + 2u - c->ring : 0u;
        const uint32_t lowest = kept > c->first_tick ? kept : c->first_tick;
        // (a moment a hair before a tick, which the clock counts already, is that tick's start: ticks_in)
        if (at < (double)ahead - 1e-6) ahead = at > (double)lowest ? (uint32_t)at : lowest;
        if (verified_view > at - 1.0) verified_view = at - 1.0;
        if (verified_view < (double)lowest) verified_view = (double)lowest;
    }
    // An in-place rerun can finish before the pair normally kept for
    // interpolation. Never expose a discarded intermediate world.
    if (c->game->uses_finish && !world_kept(c, ahead)) ahead = c->skipped_to;
    double alpha = at - (double)ahead;
    if (alpha < 0.0) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;
    if (c->mirror) { // Everybody is shown at the moment its own player is: every tick it has is the server's
        const void *earlier = ahead > c->first_tick && (!c->game->uses_finish || world_kept(c, ahead - 1u))
            ? world_at(c, ahead - 1u) : NULL;
        return (purr_view_worlds){.current = world_at(c, ahead), .previous = earlier, .alpha = (float)alpha,
            .verified = world_at(c, ahead), .verified_previous = earlier, .verified_alpha = (float)alpha,
            .verified_tick = ahead};
    }
    const uint32_t before = (uint32_t)verified_view;
    const double fraction = verified_view - (double)before;
    const uint32_t shown = fraction > 0.0 && before < c->verified ? before + 1u : before;
    return (purr_view_worlds){.current = drawn_world(c, ahead),
        .previous = ahead > c->first_tick && (!c->game->uses_finish || world_kept(c, ahead - 1u))
            ? world_at(c, ahead - 1u) : NULL,
        .alpha = (float)alpha, .verified = world_at(c, shown),
        .verified_previous = shown > c->first_tick ? world_at(c, shown - 1u) : NULL,
        .verified_alpha = fraction > 0.0 ? (float)fraction : 1.0f, .verified_tick = shown};
}

void purr_client_set_beside(purr_client *c, const bool beside)
{
    if (c) c->beside = beside;
}

void purr_client_mark_presented(purr_client *c)
{
    if (!c || !c->loaded) return;
    const purr_view_worlds view = purr_client_view(c);
    c->presented_view = view.verified_tick <= INT32_MAX
        ? (purr_view_time){(int32_t)view.verified_tick, view.verified_alpha, true} : (purr_view_time){0};
    if (!c->desc.correct_views) return;
    c->presented = true;
    c->presented_previous = view.previous != NULL;
    c->presented_tick = c->ahead;
    c->presented_alpha = view.alpha;
}

// ---------------------------------------------------------------------------
// Session

#define SESSION_EVENTS 8u

struct purr_session {
    purr_session_desc desc;
    char server_name[PURR_SERVER_NAME_BYTES]; // purr_session_name_server's, for the next join
    packet_port packets; // purr_session_hear_packets, and what it sent lately
    uint64_t generation; // purr_session_generation
    bool sharing; // purr_session_share
    // The match of another program on this machine that this one's next is (purr_session_carried)
    struct {
        bool server, client;
        uint64_t cookie;
        handover match;
        uint32_t tick; // ...as of which
    } carried;
    uint8_t *shared; // The message purr_session_share_next gave last
    purr_loopback *loopback;
    purr_server *server;
    purr_client *client;
    consensus_world kept; // The world its consensus client had when it lost the room, to come back with
    void *over;           // The world the last match left, in a game that marks what it comes to (purr_session_over)
    bool keep_differences; // purr_session_keep_differences: given to each client it has
    purr_session_state last_state;
    uint32_t own_number; // What its network calls this machine's player, in a match it hosts (purr_session_number)
    bool open; // Other machines can join its server (purr_session_open)
    bool unplayed; // The matches it starts have no player of this machine's (purr_session_play)
    uint8_t own_account[32]; // Whose player joins the one it runs now (purr_session_bind_host); zeroed, nobody checked
    purr_address joined;  // The server it last joined, and the cookie that makes it the same player there
    uint64_t cookie;
    bool kicked;          // ...which kicked it, as it heard, after it last played there
    // Why its last matches ended and what was said with it, each as it was said Disconnected: the client that knew
    // went with the match. The status says the last one's for as long as it's in none (purr_session_status_of), and
    // purr_session_next_gone each
    struct {
        purr_disconnect_reason reason;
        char message[PURR_MESSAGE_BYTES];
    } gone_of[PURR_SESSION_GONE];
    uint32_t gone; // ...and how many have (purr_session_status.disconnects)
    purr_session_event events[SESSION_EVENTS];
    uint32_t event_count;
    double last_now; // The host's time at the last update
    double paused;   // Host time that didn't pass for this machine's own match (see purr_session_update)
    double owed;     // ...and what of it the match still gets, for those who joined it, and since when
    double owed_since;
    bool swamped;    // It didn't get there in OWED_WHILE: owes nothing until an update leaves it room
    // Ticks beside the frame (purr_session_desc.alongside): the match's time at the update the views were
    // last taken after (purr_session_view), and at the one before that, which is the moment they showed
    double view_taken;
    double view_shown;

    // Host migration: the client that lost its server, offline, whose last
    // world views see until the match is back. `migrating` while no other
    // machine took it over yet, or this machine joined the one that did.
    purr_client *stale;
    bool migrating;
    double handover_since; // The host's time as that client lost its server

    traffic traffic; // Of the servers and clients it had: theirs is added as they go

    // What its matches sent, for the host to hand the game's local handlers
    // (purr_session_events): its clients' own, one after another
    purr_event_log heard;

    // A sharded game's match on this machine: every shard (purr/shards.h), and
    // this machine's player in it, `client` being its home shard's client
    purr_shards *shards;
    purr_shard_client *shard_client;
    bool watching; // An area local code watches (purr_session_watch), for whatever match it's in
    purr_shard_box watch;
    // ...and on a dedicated server, the admission it joined by (the host's,
    // which outlives the match), and its admission to each shard it follows
    // but the first, beside it (purr_hosting_client_beside), by shard
    struct purr_hosting_client *shard_front;
    struct purr_hosting_client **shard_admissions;
    bool *shard_handed; // ...and whether its client was made with it
    uint32_t shard_admission_room;
    uint64_t shard_nonce;

    purr_session_recorder recorder; // What records the match this machine runs (purr_session_record)
    // ...or follows one another machine runs: the last tick its recorder was told, of this client's world that came
    // last whole (`followed_first`: purr_client.first_tick)
    bool following;
    uint32_t followed, followed_first;
    const void *followed_client; // ...or of this shard client's
    // ...or, where the game hides nothing, records it from the frames it's sent (client_journaled)
    bool journaling;
    uint32_t journaled;
    const purr_client *journaled_client;
    purr_event_log followed_heard; // What a tick told sent, for the call
};

// A match another machine runs, recorded here: in a game that hides nothing a client is sent all that goes into a
// tick, so its recorder is told as the server's machine's is, `begin` from the world it had confirmed and `tick` with
// a journal record of each tick it confirms after. A tick that isn't the one after the last (a world that came whole
// in between) begins again from there.
static void client_journaled(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size, const void *before,
                             const void *after)
{
    purr_session *s = user;
    if (!s->recorder.begin || !s->recorder.tick) return;
    const uint32_t at = tick - s->client->history_cut;
    if (!s->journaling || s->journaled_client != s->client || tick != s->journaled + 1u || s->client->journal_restart) {
        s->client->journal_restart = false;
        s->recorder.begin(s->recorder.user, before, at);
    }
    s->recorder.tick(s->recorder.user, at, record, size, after);
    s->journaling = true;
    s->journaled = tick;
    s->journaled_client = s->client;
}

bool purr_session_follows(const purr_session *s)
{
    return s->desc.game->shards || (!s->server && (s->desc.game->client_state || (s->client && s->client->consensus)));
}

// Which way this machine's client's match reaches the recorder, asked before each update: journaled where the match has
// a journal here and the recorder takes records; else followed (record_client)
static void journal_client(purr_session *s)
{
    purr_client *c = s->client;
    if (!c) return;
    const bool journaled = s->recorder.begin && s->recorder.tick && !s->server && !purr_session_follows(s);
    c->journal = journaled ? client_journaled : NULL;
    c->journal_user = s;
    if (!journaled) s->journaling = false;
}

// The other shards this machine's player follows, to its recorder, beside its home's world at `tick`: each one's
// world as its client had it confirmed at that tick, or at its latest before it (shards' clients confirm apart)
static void record_beside(purr_session *s, const uint32_t tick)
{
    purr_view_worlds views[PURR_SESSION_VIEWS];
    uint32_t shards[PURR_SESSION_VIEWS];
    const void *worlds[PURR_SESSION_VIEWS];
    uint32_t count = purr_shard_client_views(s->shard_client, views, shards, PURR_SESSION_VIEWS);
    if (count > PURR_SESSION_VIEWS) count = PURR_SESSION_VIEWS;
    uint32_t told = 0;
    for (uint32_t i = 0; i < count; i++) {
        const purr_client *c = purr_shard_client_session(s->shard_client, shards[i]);
        if (!c || !c->loaded) continue;
        const uint32_t at = tick < c->verified ? tick : c->verified;
        if (at < first_kept(c)) continue; // Not this client's any more, or not yet
        worlds[told] = world_at(c, at);
        shards[told++] = shards[i];
    }
    s->recorder.beside(s->recorder.user, tick, told, worlds, shards);
}

// A match another machine runs, to its recorder: each tick this machine's client has had confirmed since the last
// one told, from the worlds the client still keeps of them (its ring holds the ticks up to the one it's ahead at,
// and a confirmed tick's world isn't made again), with what the session's log has of the tick that made each, as
// confirmed. After the client's update, before the host takes the log.
static void record_client(purr_session *s)
{
    const purr_client *c = s->client;
    if (!s->recorder.verified || s->server || !c || !c->loaded || c->journal) { // (journaled: recorded, not followed)
        s->following = false;
        return;
    }
    const uint32_t lowest = first_kept(c);
    // In a sharded match the home moves from shard to shard, whose ticks are numbered alike: it goes on through that,
    // while the shard it's at has the next tick confirmed
    const void *whose = s->shard_client ? (const void *)s->shard_client : (const void *)c;
    const bool on = s->following && s->followed_client == whose && (s->shard_client || s->followed_first == c->first_tick)
                 && s->followed <= c->verified && s->followed + 1u >= lowest;
    if (on && s->followed == c->verified) return;
    for (uint32_t tick = on ? s->followed + 1u : c->verified; tick <= c->verified; tick++) {
        purr_event_log_clear(&s->followed_heard);
        uint32_t at = 0;
        for (const purr_heard *heard; on && s->heard.taken && (heard = purr_event_log_next(&s->heard, &at));) {
            if (heard->tick + 1u == tick && heard->as == PURR_HEARD_VERIFIED) {
                purr_event_log_copy(&s->followed_heard, &s->heard, heard, 0); // For both kinds of handler, as a tick's own
            }
        }
        s->recorder.verified(s->recorder.user, tick - c->history_cut, world_at(c, tick), &s->followed_heard);
        if (s->shard_client && s->recorder.beside) record_beside(s, tick);
    }
    s->following = true;
    s->followed = c->verified;
    s->followed_first = c->first_tick;
    s->followed_client = whose;
}

// Each tick of the match this machine runs, to its recorder
static void recorded_tick(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    const purr_session *s = user;
    if (s->recorder.tick && s->server) s->recorder.tick(s->recorder.user, tick - s->server->history_cut, record, size, s->server->world);
}

// The match this machine runs, recorded from now on, if anything records it
static void record_server(purr_session *s)
{
    if (!s->server) return;
    const bool recorded = s->recorder.tick || s->recorder.begin;
    s->server->desc.journal = recorded ? recorded_tick : NULL;
    s->server->desc.journal_user = recorded ? s : NULL;
    if (s->recorder.begin) s->recorder.begin(s->recorder.user, s->server->world, s->server->tick - s->server->history_cut);
}

// The session's own time starts over with each match.
static void start_clock(purr_session *s, const double now)
{
    if (!++s->generation) s->generation++;
    s->last_now = now;
    s->paused = 0.0;
    s->owed = 0.0;
    s->swamped = false;
    s->view_taken = s->view_shown = now;
}

// Whether the match this machine runs has its ticks beside the frame: the host asked, the pool has a thread to
// lead them, and it's one server's match. Views are a frame behind then, whether or not a tick is running.
static bool alongside(const purr_session *s)
{
    const purr_jobs *jobs = s->desc.jobs;
    return s->desc.alongside && s->server && s->client && !s->shard_client && !s->shards && jobs && jobs->lead && jobs->led;
}

// The tick that runs beside the frame has ended, where there is one: the server and its world are as they
// are after it. Before anything of the session's reads or changes them.
static void settle(purr_session *s)
{
    if (s->server) land(s->server);
}

static void push_event(purr_session *s, const purr_session_event e)
{
    // Kept beside the event, which is taken once. Every path that leaves the session with no client says so here
    // (a match that ended, one that couldn't start), so what is kept is never an older match's.
    if (e.kind == PURR_SESSION_DISCONNECTED_EVENT) {
        const uint32_t at = s->gone++ % PURR_SESSION_GONE;
        s->gone_of[at].reason = e.reason;
        memcpy(s->gone_of[at].message, e.message, sizeof s->gone_of[at].message);
    }
    if (s->event_count < SESSION_EVENTS) s->events[s->event_count++] = e;
}

static void keep_traffic(purr_session *s, const traffic t)
{
    s->traffic.sent += t.sent;
    s->traffic.received += t.received;
}

// Its player's: in a sharded match, of every shard it followed, its home's among them
static traffic client_traffic(const purr_session *s)
{
    traffic t = {0};
    if (s->shard_client) purr_shard_client_add_traffic(s->shard_client, &t.sent, &t.received);
    else if (s->client) t = s->client->traffic;
    return t;
}

static void drop_stale(purr_session *s)
{
    if (s->stale) keep_traffic(s, s->stale->traffic);
    purr_client_destroy(s->stale);
    s->stale = NULL;
    s->migrating = false;
}

static void drop_over(purr_session *s)
{
    if (!s->over) return;
    free_world(s->desc.game, s->over);
    free(s->over);
    s->over = NULL;
}

// What the match came to is read once it's over, by a winner screen say, so its last world is copied before it goes
// with whoever ran it. Its server's where this machine ran it, and otherwise the last one its player confirmed
static void keep_over(purr_session *s)
{
    if (!s->client) return;
    drop_over(s);
    const purr_game *g = s->desc.game;
    if (!g->match_result || !s->client->loaded) return;
    s->over = purr_alloc_zeroed(1, g->world_size);
    g->copy_world(s->over, s->server ? s->server->world : world_at(s->client, s->client->verified));
}

// Lets go of the match it's in, and of what that ran on.
static void let_go_of_match(purr_session *s)
{
    if (s->desc.correct_views && (s->client || s->stale || s->server)) {
        s->desc.correct_views(s->desc.user, &(purr_view_correction){.reset = true});
    }
    keep_traffic(s, client_traffic(s));
    if (s->server) keep_traffic(s, s->server->traffic);
    if (s->client && s->client->consensus) {
        consensus_world_free(s->desc.game, &s->kept);
        s->kept = consensus_take(s->client);
    }
    if (s->shard_client) {
        purr_shard_client_destroy(s->shard_client); // Its clients, the home's among them
        s->shard_client = NULL;
    } else {
        purr_client_destroy(s->client);
    }
    // The admissions of the shards it followed, after the clients that used their endpoints
    for (uint32_t i = 0; i < s->shard_admission_room; i++) purr_hosting_client_destroy(s->shard_admissions[i]);
    free(s->shard_admissions);
    free(s->shard_handed);
    s->shard_admissions = NULL;
    s->shard_handed = NULL;
    s->shard_admission_room = 0;
    s->shard_front = NULL;
    purr_shards_destroy(s->shards);
    s->shards = NULL;
    purr_server_destroy(s->server);
    purr_loopback_destroy(s->loopback);
    drop_stale(s);
    s->client = NULL;
    s->server = NULL;
    s->loopback = NULL;
    memset(s->own_account, 0, sizeof s->own_account);
    s->last_state = PURR_SESSION_OFFLINE;
    s->open = false;
}

// Ends whatever it's in, without a word to local code.
static void tear_down(purr_session *s)
{
    settle(s); // While its player is there to take the tick's world
    keep_over(s);
    let_go_of_match(s);
}

purr_session *purr_session_create(const purr_session_desc *desc)
{
    purr_session *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->desc = *desc; // A tick rate of 0 is the game's when a match starts, as builds can change
    (void)never_ends(s->desc.game, true); // What the program's last match was stopped for isn't this one's
    return s;
}

void purr_session_destroy(purr_session *s)
{
    if (!s) return;
    consensus_farewell(s->client);
    settle(s);
    let_go_of_match(s);
    drop_over(s);
    consensus_world_free(s->desc.game, &s->kept);
    purr_event_log_free(&s->heard);
    purr_event_log_free(&s->followed_heard);
    free(s->shared);
    free_handover(&s->carried.match);
    free(s);
}

void purr_session_fail(purr_session *s, const purr_disconnect_reason reason)
{
    purr_session_fail_message(s, reason, NULL);
}

void purr_session_fail_message(purr_session *s, const purr_disconnect_reason reason, const char *message)
{
    if (reason == PURR_DISCONNECT_LEFT) consensus_farewell(s->client); // The host's own stop, not a lost network
    tear_down(s);
    purr_session_event event = {.kind = PURR_SESSION_DISCONNECTED_EVENT, .reason = reason};
    copy_message(event.message, message, PURR_MESSAGE_BYTES - 1u);
    push_event(s, event);
}

void purr_session_leave(purr_session *s)
{
    if (!s->client && !s->server && !s->migrating) return;
    consensus_farewell(s->client);
    tear_down(s);
    push_event(s, (purr_session_event){.kind = PURR_SESSION_DISCONNECTED_EVENT, .reason = PURR_DISCONNECT_LEFT});
}

// A match left for another this machine starts or joins says no Disconnected in any engine (a
// menu writing its message in a label had it blanked by each join); leaving, a kick and a failure still say theirs.
void purr_session_leave_for_another(purr_session *s)
{
    if (!s->client && !s->server && !s->migrating) return;
    consensus_farewell(s->client); // Left on purpose, as purr_session_leave: an emptied consensus room closes at once
    tear_down(s);
    push_event(s, (purr_session_event){.kind = PURR_SESSION_REPLACED_EVENT});
}

// A sharded game's match on this machine: every shard of it in this process
// (purr/shards.h), each a server over loopback, and this machine's player in
// it, following its entities from shard to shard (purr/shard_client.h).
#define SHARDS_HERE 512u // Shards a match on this machine can have: two loopback endpoints each

static void shard_transports(void *user, const uint32_t shard, purr_transport out[2])
{
    const purr_session *s = user;
    if (shard < SHARDS_HERE) out[0] = purr_loopback_endpoint(s->loopback, 1u + shard);
}

static bool shard_reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport,
                        purr_address *server)
{
    const purr_session *s = user;
    (void)match;
    if (shard >= SHARDS_HERE) return false;
    *transport = purr_loopback_endpoint(s->loopback, 1u + SHARDS_HERE + shard);
    *server = purr_loopback_address(1u + shard);
    return true;
}

// Every shard of a sharded match on this machine, made anew from `start`, or
// from a checkpoint (`checkpoint`, `size`) its player comes back to with `cookie`
static void start_shards(purr_session *s, const void *start, const uint8_t *checkpoint, const uint32_t size,
                         const uint64_t cookie, const double now)
{
    s->loopback = purr_loopback_create(1);
    if (!s->loopback) {
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    purr_loopback_set_time(s->loopback, now);
    const purr_shards_desc shards = {
        .game = s->desc.game,
        .tick_rate = s->desc.tick_rate,
        .start = start,
        .seed = s->desc.entropy ? (uint32_t)s->desc.entropy() & 0x7FFFFFFFu : s->desc.seed,
        .world = s->desc.shard_world,
        .split = {s->desc.shard_split[0], s->desc.shard_split[1], s->desc.shard_split[2]},
        .most_entities = s->desc.shard_most,
        .transports = shard_transports,
        .user = s,
        .jobs = s->desc.jobs,
        .io = s->desc.io,
    };
    s->shards = checkpoint ? purr_shards_load(&shards, checkpoint, size, now) : purr_shards_create(&shards, now);
    // From a checkpoint, the shards take its players back (a round applies
    // their admissions) before this machine's says hello as one of them
    if (checkpoint && s->shards) purr_shards_update(s->shards, now);
    const purr_shard_client_desc client = {
        .client = {
            .game = s->desc.game,
            .transport = purr_loopback_endpoint(s->loopback, 1u + SHARDS_HERE),
            .server = purr_loopback_address(1u),
            .sample = s->desc.sample,
            .user = s->desc.user,
            .lead = 0, // Its inputs go straight in: the shards tick right after it
            .jobs = s->desc.jobs,
            .now_ns = s->desc.now_ns,
            .resim_budget = s->desc.resim_budget,
            .guess_seconds = s->desc.guess_seconds,
            .correct_views = s->desc.correct_views,
            .events = &s->heard,
            .cookie = cookie,
        },
        .reach = shard_reach,
        .user = s,
    };
    s->shard_client = s->shards ? purr_shard_client_create(&client, now) : NULL;
    if (!s->shard_client) {
        tear_down(s);
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    s->client = purr_shard_client_home(s->shard_client);
    s->last_state = PURR_SESSION_CONNECTING;
}

static void let_carried_go(purr_session *s)
{
    free_handover(&s->carried.match);
    memset(&s->carried, 0, sizeof s->carried);
}

enum { CARRIED_SERVER = 1, CARRIED_CLIENT = 2 };

uint32_t purr_session_carry(const purr_session *s, uint8_t *out, const uint32_t capacity)
{
    if (!s || !s->client || s->shards || s->shard_client) return 0;
    const purr_server *server = s->server;
    const uint64_t cookie = server ? s->client->cookie : s->cookie;
    if (!cookie) return 0;
    const uint32_t size = 9u + (server ? 4u + handover_capacity(server->players) : 0u);
    if (!out || capacity < size) return size;
    purr_writer w = {out, capacity, 0, false, false};
    purr_write_u8(&w, server ? CARRIED_SERVER : CARRIED_CLIENT);
    purr_write_u64(&w, cookie);
    if (server) {
        purr_write_u32(&w, server->tick);
        write_handover(server, &w);
    }
    return w.size;
}

bool purr_session_carried(purr_session *s, const uint8_t *bytes, const uint32_t size)
{
    let_carried_go(s);
    purr_reader r = {bytes, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    const uint64_t cookie = purr_read_u64(&r);
    s->carried.tick = kind == CARRIED_SERVER ? purr_read_u32(&r) : 0u;
    if (r.failed || !cookie || (kind != CARRIED_SERVER && kind != CARRIED_CLIENT)) return false;
    if (kind == CARRIED_SERVER && !read_handover(r.data + r.at, r.size - r.at, purr_game_players(s->desc.game), &s->carried.match)) {
        let_carried_go(s);
        return false;
    }
    s->carried.cookie = cookie;
    s->carried.server = kind == CARRIED_SERVER;
    s->carried.client = kind == CARRIED_CLIENT;
    return true;
}

bool purr_session_carried_joins(const purr_session *s)
{
    return s->carried.client;
}

// A server with this machine's player on it, over loopback, and no one else
// until it's opened.
// Use the same match-specific comparison tag for the local host and joining players.
static void session_account_tag(const purr_server *server, uint8_t identity[32])
{
    const uint8_t anonymous[32] = {0};
    if (!server->scoped_accounts || !memcmp(identity, anonymous, 32)) return;
    purr_sha256 hash;
    purr_sha256_init(&hash);
    purr_sha256_add(&hash, server->account_salt, 32);
    purr_sha256_add(&hash, identity, 32);
    purr_sha256_end(&hash, identity);
}

bool purr_session_bind_host(purr_session *s, const void *account, const uint32_t size)
{
    purr_server *server = s->server;
    if (!account || !size || !server || !s->client) return false;
    uint8_t tag[32];
    purr_sha256_of(account, size, tag);
    session_account_tag(server, tag);
    if (s->client->watches) { // Who they are in the match is found as they join it (on_hello)
        memcpy(s->own_account, tag, 32);
        return true;
    }
    if (!s->client->loaded || s->open) return false;
    const uint32_t me = (uint32_t)s->client->player;
    if (me >= server->players || !server->connections[me].local) return false;
    const uint8_t empty[32] = {0};
    if (memcmp(server->identities[me], empty, 32)) return !memcmp(server->identities[me], tag, 32);
    for (uint32_t i = 0; i < server->players; i++)
        if (server->digests[i] && !memcmp(server->identities[i], tag, 32)) return false;
    memcpy(server->identities[me], tag, 32);
    return true;
}

void purr_session_open_denied(purr_session *s, const purr_disconnect_reason reason, const char *why)
{
    purr_session_event event = {.kind = PURR_SESSION_DISCONNECTED_EVENT, .reason = reason};
    copy_message(event.message, why && *why ? why : purr_disconnect_sentence(event.reason), PURR_MESSAGE_BYTES - 1u);
    push_event(s, event);
}

static purr_identity session_identity(void *user, const uint32_t transport, const purr_address peer, uint8_t identity[32])
{
    const purr_session *s = user;
    if (transport == 0) {
        memcpy(identity, s->own_account, 32);
        return PURR_IDENTITY_KNOWN;
    }
    if (!s->desc.identity) return PURR_IDENTITY_DENIED; // Inherited bindings require a verifier.
    const purr_identity result = s->desc.identity(s->desc.identity_user, transport, peer, identity);
    if (result == PURR_IDENTITY_KNOWN) session_account_tag(s->server, identity);
    return result;
}

static void session_accounts(purr_server *server, const handover *previous)
{
    if (!server || !server->desc.identity || !server->game->host_migration) return;
    server->scoped_accounts = true;
    if (previous && previous->identities) memcpy(server->account_salt, previous->account_salt, 32);
    else purr_sha256_of(server->cookie_key, sizeof server->cookie_key, server->account_salt);
}

// The client on the machine that runs the match's server: its player's, over loopback, or one that only shows the match
// (purr_session_play). `base` is what the server went on from, if anything: nothing to send
static purr_client *client_here(purr_session *s, const void *base, const uint64_t cookie, const bool watches, const double now)
{
    const purr_client_desc desc = {
        .game = s->desc.game,
        .transport = watches ? (purr_transport){0} : purr_loopback_endpoint(s->loopback, 2),
        .server = purr_loopback_address(1),
        .sample = s->desc.sample,
        .user = s->desc.user,
        .lead = 0, // Its inputs go straight in: the server ticks right after it
        .cookie = cookie,
        .jobs = s->desc.jobs,
        .base = base,
        .now_ns = s->desc.now_ns,
        .resim_budget = s->desc.resim_budget,
        .guess_seconds = s->desc.guess_seconds,
        .correct_views = s->desc.correct_views,
        .events = &s->heard,
    };
    purr_client *c = purr_client_create(&desc, now);
    if (!c) return NULL;
    c->mirror = s->server; // Its worlds are the server's: the match is ticked once here
    c->watches = watches;
    return c;
}

static void start_server(purr_session *s, const void *start, const void *world, const purr_player_set players,
                         const double now)
{
    purr_session_leave_for_another(s);
    if (s->desc.game->shards && !world) {
        if (s->unplayed) {
            purr_session_fail_message(s, PURR_DISCONNECT_FAILED, "A sharded match can't run on a machine that has no player in "
                                      "it. Let this machine play too, or build the game's dedicated server.");
            return;
        }
        start_clock(s, now);
        start_shards(s, start, NULL, 0, 0, now);
        return;
    }
    start_clock(s, now);
    s->loopback = purr_loopback_create(1);
    if (!s->loopback) {
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    purr_loopback_set_time(s->loopback, now);
    const handover *carried = world && s->carried.server ? &s->carried.match : NULL;
    const resumed at = carried ? resumed_at(carried, s->carried.tick) : (resumed){.players = players};
    const purr_server_desc server = {
        .game = s->desc.game,
        .tick_rate = s->desc.tick_rate,
        .timeout = s->desc.timeout,
        .start = start,
        .transports = {purr_loopback_endpoint(s->loopback, 1)},
        .local_first = true,
        .local_number = s->own_number,
        .wait_for_first = true,
        .world = world,
        .players = at.players,
        .joining = at.joining,
        .leaving = at.leaving,
        .replaced = at.replaced,
        .saved = world && !carried,
        .digests = carried ? carried->digests : NULL,
        .identities = carried ? (const uint8_t (*)[32])carried->identities : NULL,
        .banned = carried ? carried->banned : (purr_player_set){0},
        .ban_messages = carried ? (const char (*)[PURR_MESSAGE_BYTES])carried->ban_messages : NULL,
        .jobs = s->desc.jobs,
        .io = s->desc.io,
        .entropy = s->desc.entropy,
        .seed = s->desc.seed,
        .identity_user = s,
        .identity = (s->desc.identity || (carried && carried->identities)) ? session_identity : NULL,
    };
    s->server = purr_server_create(&server, now);
    session_accounts(s->server, carried);
    s->client = s->server ? client_here(s, world, carried ? s->carried.cookie : 0u, s->unplayed, now) : NULL;
    let_carried_go(s);
    if (!s->client) {
        tear_down(s);
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    s->server->mirrors_local = true;
    // ...and so is its start, whose events its local handlers hear at its first world (hear_start)
    s->client->start_heard = s->server->start_heard;
    s->server->start_heard = (purr_event_log){0};
    s->last_state = PURR_SESSION_CONNECTING;
    record_server(s);
}

void purr_session_play(purr_session *s, const bool plays)
{
    s->unplayed = !plays;
}

bool purr_session_watches(const purr_session *s)
{
    return s->client && s->client->watches;
}

// Whether someone new has a place in the match (on_hello): one nobody has had, or that of a player who is away
static bool place_left(const purr_server *s)
{
    for (uint32_t i = 0; i < s->players; i++) {
        if (s->connections[i].used) continue;
        if (!s->digests[i]) return true;
        if (!purr_players_has(&s->present, i) && !purr_players_has(&s->joining, i) && !purr_players_has(&s->admitted, i)
            && !purr_players_has(&s->banned, i)) return true;
    }
    return false;
}

purr_disconnect_reason purr_session_play_here(purr_session *s, const char **message)
{
    *message = "";
    if (!purr_session_watches(s)) return PURR_DISCONNECT_FAILED;
    settle(s); // The tick on its way is the server's alone from here
    // An account that has played there has its place, unless it's kept out of it
    const uint8_t anonymous[32] = {0};
    const bool known = memcmp(s->own_account, anonymous, 32) != 0;
    bool has_place = false;
    for (uint32_t i = 0; known && i < s->server->players; i++) {
        if (!s->server->digests[i] || memcmp(s->own_account, s->server->identities[i], 32)) continue;
        if (purr_players_has(&s->server->banned, i)) {
            *message = s->server->ban_messages[i];
            return PURR_DISCONNECT_BANNED;
        }
        has_place = true;
    }
    if (!has_place && !place_left(s->server)) return PURR_DISCONNECT_FULL;
    purr_client *plays = client_here(s, NULL, 0u, false, s->last_now - s->paused);
    if (!plays) {
        *message = "Not enough memory to join.";
        return PURR_DISCONNECT_FAILED;
    }
    if (s->desc.correct_views) s->desc.correct_views(s->desc.user, &(purr_view_correction){.reset = true});
    keep_traffic(s, s->client->traffic);
    purr_client_destroy(s->client);
    s->client = plays;
    s->last_state = PURR_SESSION_CONNECTING;
    push_event(s, (purr_session_event){.kind = PURR_SESSION_REPLACED_EVENT});
    return PURR_DISCONNECT_LEFT;
}

void purr_session_start(purr_session *s, const void *start, const double now)
{
    start_server(s, start, NULL, (purr_player_set){0}, now);
}

void purr_session_start_from(purr_session *s, const void *world, const purr_player_set players, const double now)
{
    start_server(s, NULL, world, players, now);
}

static purr_transport around(const purr_session *s, const purr_transport network, const bool hosts, const purr_address server)
{
    return s->desc.around && network.send ? s->desc.around(s->desc.around_user, network, hosts, server) : network;
}

bool purr_session_open(purr_session *s, const purr_transport network)
{
    purr_transport *mine = s->server ? &s->server->desc.transports[1] : NULL;
    const bool spare = network.send && (!mine || mine->send); // No match to take it, or it has one already
    if (spare && network.close) network.close(network.self);
    if (!mine || (!mine->send && !network.send)) return false;
    if (!mine->send) {
        // A network the game's input doesn't go on carries no match of it: said, and the match stays as it was
        if (!input_goes(s->desc.game, &network)) {
            if (network.close) network.close(network.self);
            return false;
        }
        *mine = around(s, network, true, (purr_address){0});
    }
    s->server->closed = false;
    s->open = true;
    return true;
}

void purr_session_close(purr_session *s)
{
    if (s->server) s->server->closed = true;
    s->open = false;
}

void purr_session_unopen(purr_session *s, const char *message)
{
    if (!s->server || !s->server->desc.transports[1].send) return;
    purr_session_kick_all(s, message);
    purr_session_close(s);
    const purr_transport was = s->server->desc.transports[1];
    s->server->desc.transports[1] = (purr_transport){0};
    if (was.close) was.close(was.self);
}

bool purr_session_kick(purr_session *s, const purr_player_id player, const char *message)
{
    settle(s);
    return s->server && purr_server_kick(s->server, player, message);
}

void purr_session_kick_all(purr_session *s, const char *message)
{
    settle(s);
    for (int32_t i = 0; s->server && i < (int32_t)s->server->players; i++) {
        purr_server_kick(s->server, purr_player_from_index(i), message);
    }
}

bool purr_session_ban(purr_session *s, const purr_player_id player, const char *message)
{
    settle(s);
    return s->server && purr_server_ban(s->server, player, message);
}

bool purr_session_unban(purr_session *s, const purr_player_id player)
{
    settle(s);
    return s->server && purr_server_unban(s->server, player);
}

bool purr_session_lost(purr_session *s, const purr_address address)
{
    settle(s);
    return s->server && purr_server_lost(s->server, 1u, address);
}

void purr_session_number(purr_session *s, const uint32_t number)
{
    if (s->own_number == number) return;
    s->own_number = number;
    purr_server *server = s->server;
    if (!server) return;
    server->desc.local_number = number; // What a join of this machine's player says from here
    for (uint32_t i = 0; i < server->players; i++) {
        const connection *c = &server->connections[i];
        if (c->used && c->local && c->greeted) number_player(server, i, number, false);
    }
}

purr_player_id purr_session_player_at(const purr_session *s, const purr_address address, bool *ready)
{
    if (ready) *ready = false;
    const purr_server *server = s->server;
    // (No tick is waited for: one that runs beside the frame runs the game's systems, tick_run, which reads and
    // writes no connection)
    for (uint32_t i = 0; server && i < server->players; i++) {
        const connection *c = &server->connections[i];
        if (!c->used || c->local || c->transport != 1u || !purr_address_equal(c->address, address)) continue;
        if (ready) *ready = c->greeted && !c->sending;
        return purr_player_from_index((int32_t)i);
    }
    return (purr_player_id){0};
}

// A shard of the dedicated server's sharded world this session joined at its
// front: let into its match over the front's connection, then followed there
static bool shard_join_reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport,
                             purr_address *server)
{
    purr_session *s = user;
    if (!s->shard_front || !match) return false;
    if (shard >= s->shard_admission_room) {
        uint32_t room = s->shard_admission_room ? s->shard_admission_room : 8u;
        while (room <= shard) room *= 2u;
        purr_hosting_client **grown = realloc(s->shard_admissions, room * sizeof *grown);
        if (!grown) return false;
        s->shard_admissions = grown;
        bool *handed = realloc(s->shard_handed, room * sizeof *handed);
        if (!handed) return false;
        s->shard_handed = handed;
        memset(grown + s->shard_admission_room, 0, (room - s->shard_admission_room) * sizeof *grown);
        memset(handed + s->shard_admission_room, 0, (room - s->shard_admission_room) * sizeof *handed);
        s->shard_admission_room = room;
    }
    purr_hosting_client **admission = &s->shard_admissions[shard];
    if (!*admission) {
        uint64_t nonce = s->desc.entropy ? s->desc.entropy() : 0u;
        if (!nonce) nonce = next_random(&s->shard_nonce) | 1u;
        *admission = purr_hosting_client_beside(s->shard_front, match, nonce, s->last_now);
        return false; // Once it's let in
    }
    const purr_hosting_result result = purr_hosting_client_result(*admission);
    if (result == PURR_HOSTING_PENDING) return false;
    if (result != PURR_HOSTING_ACCEPTED) { // Asked again at the next update
        purr_hosting_client_destroy(*admission);
        *admission = NULL;
        return false;
    }
    *transport = purr_hosting_client_transport(*admission);
    *server = purr_hosting_client_address(*admission);
    s->shard_handed[shard] = true;
    return true;
}

// Admissions to shards the session follows go on as their clients do: an
// endpoint goes once its client has
static void update_admissions(purr_session *s)
{
    for (uint32_t i = 0; i < s->shard_admission_room; i++) {
        purr_hosting_client *a = s->shard_admissions[i];
        if (!a) continue;
        purr_hosting_client_update(a, s->last_now);
        if (s->shard_handed[i] && s->shard_client && !purr_shard_client_session(s->shard_client, i)) {
            purr_hosting_client_destroy(a);
            s->shard_admissions[i] = NULL;
            s->shard_handed[i] = false;
        }
    }
}

void purr_session_name_server(purr_session *s, const char *name)
{
    s->server_name[0] = '\0';
    if (name) copy_name(s->server_name, name);
}

void purr_session_set_tick_rate(purr_session *s, const uint32_t tick_rate)
{
    s->desc.tick_rate = tick_rate;
}

void purr_client_set_timeout(purr_client *c, const uint32_t seconds)
{
    c->desc.timeout = seconds;
}

void purr_session_set_timeout(purr_session *s, const uint32_t seconds)
{
    s->desc.timeout = seconds;
    if (s->server) s->server->desc.timeout = seconds;
    if (s->shard_client) purr_shard_client_set_timeout(s->shard_client, seconds);
    else if (s->client) purr_client_set_timeout(s->client, seconds);
}

uint32_t purr_session_timeout(const purr_session *s)
{
    const purr_transport *on = s->server ? &s->server->desc.transports[1] : s->client ? &s->client->desc.transport : NULL;
    return on && on->says_lost ? 0u : (uint32_t)timeout_of(s->desc.game, s->desc.timeout);
}

void purr_session_set_late_join(purr_session *s, const int32_t late_join)
{
    s->desc.late_join = late_join;
}

int32_t purr_session_late_join(const purr_session *s)
{
    return late_join_of(s->desc.game, s->desc.late_join);
}

static void join_session(purr_session *s, purr_transport network, const purr_address server, const double now,
                         const bool consensus)
{
    // Joining the match's next server, it's the same player, whatever the address
    const bool migrating = s->migrating && !consensus;
    if (migrating) s->migrating = false; // Views see the last world until this one arrives
    else purr_session_leave_for_another(s);
    start_clock(s, now);
    if (!migrating && !purr_address_equal(server, s->joined)) {
        s->cookie = 0;
        s->kicked = false;
    }
    if (!migrating && s->carried.client) s->cookie = s->carried.cookie;
    let_carried_go(s);
    s->joined = server;
    // On a network the game's input doesn't go on, no match is joined: the game hears why
    char why[PURR_MESSAGE_BYTES];
    if (!purr_session_input_fits(s->desc.game, &network, why, sizeof why)) {
        fprintf(stderr, "purr: %s\n", why);
        if (network.close) network.close(network.self);
        why[0] = 'T'; // A message starts its sentence
        purr_session_fail_message(s, PURR_DISCONNECT_FAILED, why);
        return;
    }
    if (consensus) {
        const char *reason = consensus_refusal(s->desc.game, s->desc.tick_rate, &network);
        if (reason) {
            if (network.close) network.close(network.self);
            purr_session_fail_message(s, PURR_DISCONNECT_FAILED, reason);
            return;
        }
    } else network = around(s, network, false, server);
    const purr_client_desc client = {
        .game = s->desc.game,
        .transport = network,
        .server = server,
        .sample = s->desc.sample,
        .user = s->desc.user,
        .tick_rate = s->desc.tick_rate,
        .timeout = s->desc.timeout,
        .late_join = s->desc.late_join,
        .lead = 1,
        .lead_frame = true,
        .cookie = s->cookie,
        .knew_kick = s->kicked && !migrating,
        .jobs = s->desc.jobs,
        .base = migrating && s->stale ? purr_client_verified_world(s->stale) : NULL, // Most of it, most likely
        .now_ns = s->desc.now_ns,
        .resim_budget = s->desc.resim_budget,
        .guess_seconds = s->desc.guess_seconds,
        .correct_views = s->desc.correct_views,
        .events = &s->heard,
        .edits = &s->desc.edits,
    };
    if (s->desc.game->shards && !migrating) { // A sharded world, joined at its front: its root shard
        s->shard_nonce = purr_hash(&server, sizeof server) ^ (uint64_t)(now * 1e6);
        s->shard_front = purr_hosting_client_of(network); // On a dedicated server: the admission it joined by
        const purr_shard_client_desc sharded = {.client = client, .reach = shard_join_reach, .user = s};
        s->shard_client = purr_shard_client_create(&sharded, now);
        s->client = s->shard_client ? purr_shard_client_home(s->shard_client) : NULL;
    } else {
        s->client = create_client(&client, now, consensus);
    }
    // A world it had in the room it lost, if this is that room: the relay says
    if (consensus && s->client) {
        s->client->consensus->claim = s->kept;
        s->kept = (consensus_world){0};
    } else {
        consensus_world_free(s->desc.game, &s->kept);
    }
    if (!s->client) {
        if (network.close) network.close(network.self);
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    name_server(s->client, s->server_name, server);
    s->server_name[0] = '\0'; // Its join's alone
    if (migrating && s->stale) {
        s->client->commands = s->stale->commands;
        s->stale->commands = (command_queue){0};
        s->client->commands_rebase = true;
        s->client->patience = HANDOVER_SECONDS - (now - s->handover_since);
    }
    s->last_state = PURR_SESSION_CONNECTING;
}

void purr_session_join(purr_session *s, purr_transport network, const purr_address server, const double now)
{
    join_session(s, network, server, now, false);
}

const char *purr_session_consensus_refusal(const purr_game *game, const uint32_t tick_rate)
{
    return consensus_game_refusal(game, tick_rate);
}

void purr_session_join_consensus(purr_session *s, purr_transport network, const purr_address relay, const void *opened,
                                 const double now)
{
    const purr_game *g = s->desc.game;
    uint8_t *said = opened && g->start_size ? purr_alloc_zeroed(1, g->start_size) : NULL; // (The last match's, maybe)
    if (said) memcpy(said, opened, g->start_size);
    join_session(s, network, relay, now, true);
    if (!said) return;
    if (!s->client || !s->client->consensus) {
        free(said);
        return;
    }
    consensus_client *room = s->client->consensus;
    room->said = said;
    // They went ahead of anything else of this player's
    for (uint32_t at = 0, n = 0; consensus_opening_next(g, said, &at, &n);) room->uploaded++;
}

void purr_session_send_opening(purr_session *s)
{
    if (s->client && s->client->consensus) s->client->consensus->says = true;
}

// Whether `c` has what its machine needs to go on with the match when the server goes: the world, and the
// server's word of where to meet.
static bool has_handover(const purr_client *c)
{
    return !c->game->client_state && !c->game->stored && c->loaded && c->handover.version && c->handover.key[0];
}

// Whether `c`, offline now, lost a server whose match another machine can take
// over: the server said where to meet, and it went, or stopped answering.
static bool can_migrate(const purr_client *c)
{
    return has_handover(c)
        && (c->reason == PURR_DISCONNECT_TIMED_OUT || (c->reason == PURR_DISCONNECT_SERVER_LEFT && c->handed_over));
}

// The match waits to change hands: this machine's client keeps its last world
// for views, and its room goes, to be found again (see purr_session_migrating).
static void begin_migration(purr_session *s)
{
    purr_client *c = s->client;
    if (c->desc.transport.close) c->desc.transport.close(c->desc.transport.self);
    c->desc.transport = (purr_transport){0};
    drop_stale(s);
    s->stale = c;
    s->client = NULL;
    s->migrating = true;
    s->handover_since = s->last_now;
}

// The match's next host went before this machine reached it (it left at once, or the relay hadn't heard yet that the
// last one had): the room is asked again who hosts it, as after the last host. False where this machine isn't on its
// way back to a match, or was for too long.
static bool host_lost_again(purr_session *s)
{
    purr_client *c = s->client;
    if (!c || s->server || !s->stale || s->migrating || c->state == PURR_SESSION_CONNECTED) return false;
    if (s->last_now - s->handover_since > HANDOVER_SECONDS) return false;
    free_commands(&s->stale->commands);
    s->stale->commands = c->commands; // What this player sent meanwhile, for the host it finds
    c->commands = (command_queue){0};
    keep_traffic(s, c->traffic);
    purr_client_destroy(c); // Closes the room it was in
    s->client = NULL;
    s->migrating = true;
    return true;
}

bool purr_session_host_lost(purr_session *s)
{
    purr_client *c = s->client;
    if (!c || s->server || s->shards || s->shard_client || s->stale || s->migrating) return false;
    if (c->state == PURR_SESSION_OFFLINE || !has_handover(c)) return false;
    go_offline(c, PURR_DISCONNECT_TIMED_OUT); // As the server's silence would have, its timeout later
    finish_view_correction(c);
    begin_migration(s);
    return true;
}

void purr_session_away(purr_session *s)
{
    if (s->client && s->client->consensus) s->client->consensus->away = true;
}

bool purr_session_room_over(const purr_session *s)
{
    return s->client && s->client->consensus && s->client->consensus->sealed;
}

void purr_session_room_lost(purr_session *s, const char *why)
{
    if (s->client && s->client->consensus) {
        purr_session_fail_message(s, PURR_DISCONNECT_FAILED, "Lost the connection to the consensus room.");
        return;
    }
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    if (purr_session_migrating(s, code, key) || purr_session_host_lost(s) || host_lost_again(s)) return;
    if (s->server) {
        purr_session_fail_message(s, PURR_DISCONNECT_FAILED,
                                  why[0] ? why : "the room closed, because the relay closed it or can't be reached");
    } else if (s->client && s->client->state == PURR_SESSION_CONNECTED) {
        purr_session_fail_message(s, PURR_DISCONNECT_SERVER_LEFT, "the host left, so the match ended");
    } else {
        purr_session_fail_message(s, PURR_DISCONNECT_FAILED, why[0] ? why : "couldn't reach the room's host");
    }
}

// The server's streams with each machine that joined, or a client's with its server
static void send_shares(purr_session *s)
{
    purr_server *server = s->server;
    for (uint32_t i = 0; server && i < server->players; i++) {
        connection *c = &server->connections[i];
        if (!c->used || !c->greeted || c->local) continue;
        send_share(share_of(&c->share, c->nonce), &server->desc.transports[c->transport], c->address, server->cookies[i],
                   c->limit, c->rtt_ms, c->reliable, server->now, &server->traffic);
    }
    purr_client *c = s->client;
    if (!server && c && !c->consensus && c->welcomed && c->state != PURR_SESSION_OFFLINE) {
        send_share(share_of(&c->share, c->nonce), &c->desc.transport, c->desc.server, c->cookie, c->limit, c->rtt_ms, c->reliable, c->now,
                   &c->traffic);
    }
    if (c && c->consensus) consensus_send_tools(c);
}

// Packets come from the server this machine's player is at home on, once each, whichever others it follows
static void hear_packets_at_home(purr_session *s)
{
    for (uint32_t i = 0; s->shard_client && i < purr_shard_client_room(s->shard_client); i++) {
        purr_client *c = purr_shard_client_session(s->shard_client, i);
        if (c) c->packets = NULL;
    }
    s->client->packets = &s->packets;
}

bool purr_session_inputs_first(const purr_session *s)
{
    return s->client && !s->server && !s->shard_client && !s->client->consensus && s->client->loaded && runs_long(s->client);
}

bool purr_session_update_first(purr_session *s, const double now)
{
    if (!purr_session_inputs_first(s)) return false;
    purr_client *c = s->client;
    hear_packets_at_home(s);
    c->sharing = s->sharing;
    journal_client(s);
    c->begun = begin_client(c, now - s->paused);
    return c->begun && c->sampled_first;
}

void purr_session_update(purr_session *s, const double now)
{
    if (!s->client) return;
    purr_event_log_waits(&s->heard);
    hear_packets_at_home(s);
    s->client->sharing = s->sharing && !s->server;
    if (s->server) s->server->sharing = s->sharing;
    journal_client(s);
    // This machine's server stops whenever the machine does (a breakpoint, a
    // browser that froze the page), and its player with it. Beyond the ticks
    // the server can run in one update, which it would drop anyway, that time
    // didn't pass for the match: neither side went quiet, and there's nothing
    // to catch up. A client of another machine keeps to the real time.
    const double most = s->server ? (double)MAX_TICKS / (double)s->server->desc.tick_rate : 0.0;
    //
    // While others are in the match it owes them up to OWED_SECONDS of that, as a server with no player on its own
    // machine does (keep_owed): the updates after give it back, none with more ticks than one may run anyway. Alone on
    // this machine nobody's clock ran on, and the match goes on where it stopped.
    const double passed = now - s->last_now;
    const bool owes = s->server && !s->shard_client && others_joined(s->server);
    if (!owes) s->owed = 0.0;
    if (s->server && passed > most) {
        s->paused += passed - most;
        if (owes && !s->swamped) {
            if (s->owed <= 0.0) s->owed_since = now;
            s->owed = s->owed + passed - most < OWED_SECONDS ? s->owed + passed - most : OWED_SECONDS;
        }
    } else if (s->server) {
        const double back = s->owed < most - passed ? s->owed : most - passed;
        s->owed -= back;
        s->paused -= back;
        s->swamped = false;
    }
    // A machine too slow for the match would owe for ever, every update of its as long as one can be: it drops it
    if (s->owed > 0.0 && now - s->owed_since > OWED_WHILE) {
        s->owed = 0.0;
        s->swamped = true;
    }
    s->last_now = now;
    const double t = now - s->paused;

    if (s->loopback) purr_loopback_set_time(s->loopback, t);
    if (s->shard_client) { // Every shard, then this machine's player, now at home wherever its entities are
        update_admissions(s);
        purr_shard_client_watch(s->shard_client, s->watching ? &s->watch : NULL);
        purr_shard_client_update(s->shard_client, t);
        if (s->shards) {
            purr_shards_update(s->shards, t);
            purr_shard_client_update(s->shard_client, t);
        }
        s->client = purr_shard_client_home(s->shard_client);
        hear_packets_at_home(s);
    } else {
        update_client(s->client, t); // Its inputs for the ticks the server runs now
        // A tick that runs beside the frame is left to it for as long as nothing needs it ended: the views
        // (they show the moment of the update they were last taken after, so a tick begun since isn't theirs
        // yet) or the next tick, which is due. The server hears and sends nothing meanwhile.
        purr_server *server = s->server;
        const bool held = server && server->flying && !__atomic_load_n(&server->flight_done, __ATOMIC_ACQUIRE)
            && server->flew_at > s->view_taken
            && (uint64_t)server->clock_base + ticks_in(t - server->clock_start, server->desc.tick_rate) <= (uint64_t)server->tick + 1u;
        if (server && !held) {
            server->twin = s->client;
            server->alongside = alongside(s);
            const double left = s->owed * (double)server->desc.tick_rate + 0.5;
            server->host_owes = left < (double)OWED_TICKS_MOST ? (uint32_t)left : OWED_TICKS_MOST;
            purr_server_update(server, t);
            server->twin = NULL;
        }
        if (!s->client->consensus) update_client(s->client, t); // What the server just said
    }

    const char *why = never_ends(s->desc.game, true);
    if (why && (s->client || s->server || s->migrating)) { // Else it was this machine's own code, in no match
        purr_session_fail_message(s, PURR_DISCONNECT_FAILED, why);
        return;
    }

    if (s->sharing) send_shares(s);
    if (s->client && s->client->consensus) consensus_say_packet_types(s->client);
    record_client(s);
    const purr_client_status status = purr_client_status_of(s->client);
    if (!s->server && status.cookie) s->cookie = status.cookie;
    if (status.state == PURR_SESSION_CONNECTED) s->kicked = false; // Played there since
    if (status.state == PURR_SESSION_OFFLINE && !s->server
        && (status.reason == PURR_DISCONNECT_KICKED || status.reason == PURR_DISCONNECT_BANNED)) s->kicked = true;
    if (status.state == PURR_SESSION_CONNECTED && s->last_state != PURR_SESSION_CONNECTED) {
        drop_over(s); // The one before this is no longer asked for
        // Back in a match that changed hands, it was never out of it
        if (!s->stale) {
            push_event(s, (purr_session_event){.kind = PURR_SESSION_CONNECTED_EVENT, .reason = PURR_DISCONNECT_LEFT});
        } else if (s->desc.correct_views) {
            // Keep visual errors while the stale world is drawn. Adoption
            // restarts the network tick timeline: equal numeric ticks cannot
            // prove matching match timestamps, so the new history resets.
            s->desc.correct_views(s->desc.user, &(purr_view_correction){.reset = true});
            discard_view_correction(s->client); // Coalesce its initial snapshot reset with adoption.
        }
        drop_stale(s);
    }
    if (status.state == PURR_SESSION_OFFLINE && !s->server && !s->stale && can_migrate(s->client)) {
        finish_view_correction(s->client);
        begin_migration(s);
        return;
    }
    if (status.state == PURR_SESSION_OFFLINE) {
        purr_session_event gone = {.kind = PURR_SESSION_DISCONNECTED_EVENT, .reason = status.reason};
        memcpy(gone.message, status.message, sizeof gone.message);
        tear_down(s);
        push_event(s, gone);
        return;
    }
    s->last_state = status.state;
    finish_view_correction(s->client);
}

// Seconds after `now` until a clock that started at `start`, at `rate`, counts
// its next tick (ticks_in), aimed at the tick itself rather than ticks_in's
// hair before it, so an update then always finds it due.
static double until_next(const double start, const uint32_t rate, const double now)
{
    return start + (double)(ticks_in(now - start, rate) + 1u) / (double)rate - now;
}

bool purr_session_send_command(purr_session *s, const uint8_t *data, const uint32_t size)
{
    return s && purr_client_send_command(s->client, data, size);
}

bool purr_session_send_host_command(purr_session *s, const uint8_t *data, const uint32_t size)
{
    if (!s || !s->server || !data || !size || big_command(size)) return false;
    const purr_game *g = s->server->game;
    uint32_t channel = 0;
    if (!g->host_command || !g->host_command(data, size) || !g->check_command(data, size, &channel)) return false;
    settle(s);
    return append_command(&s->server->own, channel, 0u, data, size);
}

uint64_t purr_session_generation(const purr_session *s)
{
    return s ? s->generation : 0u;
}

uint32_t purr_session_missed_events(purr_session *s)
{
    uint32_t missed = s && s->client ? purr_client_missed_events(s->client) : 0u;
    for (uint32_t i = 0; s && s->shard_client && i < purr_shard_client_room(s->shard_client); i++) {
        purr_client *c = purr_shard_client_session(s->shard_client, i);
        if (c && c != s->client) missed += purr_client_missed_events(c);
    }
    return missed;
}

bool purr_session_hear_packets(purr_session *s, const uint32_t *types, const uint32_t count, const purr_packet_fn receive,
                               void *user)
{
    if (!s || count > PURR_PACKET_TYPES || (count && (!types || !receive))) return false;
    packet_port *port = &s->packets;
    port->receive = receive;
    port->user = user;
    if (port->type_count == count && (!count || !memcmp(port->types, types, count * sizeof *types))) return true;
    if (count) memcpy(port->types, types, count * sizeof *types);
    port->type_count = count;
    if (!++port->serial) port->serial++;
    return true;
}

void purr_session_packet_counts(const purr_session *s, purr_packet_counts *out)
{
    *out = s ? s->packets.counts : (purr_packet_counts){0};
}

purr_packet_result purr_packet_count(purr_packet_counts *counts, const uint32_t type, const uint32_t size, const double now)
{
    if (size > PURR_PACKET_BYTES) return PURR_PACKET_TOO_BIG;
    uint32_t at = 0, oldest = 0;
    for (; at < counts->sent_count && counts->sent[at].type != type; at++) {
        if (counts->sent[at].credit.at < counts->sent[oldest].credit.at) oldest = at;
    }
    if (at == counts->sent_count) {
        // Past the most types it keeps count of, the one sent longest ago makes room: `all` holds whatever they do
        if (counts->sent_count < PURR_PACKET_TYPES) counts->sent_count++;
        else at = oldest;
        counts->sent[at].type = type;
        counts->sent[at].credit = (purr_packet_credit){0};
    }
    purr_packet_credit *one = &counts->sent[at].credit;
    if (packet_credit_now(one, now, PACKETS_PER_SECOND, PACKETS_BURST) < 1.0) return PURR_PACKET_TOO_OFTEN;
    if (packet_credit_now(&counts->all, now, PACKETS_ALL_PER_SECOND, PACKETS_ALL_BURST) < 1.0) return PURR_PACKET_TOO_MANY;
    one->left -= 1.0;
    counts->all.left -= 1.0;
    return PURR_PACKET_SENT;
}

purr_packet_result purr_session_send_packet(purr_session *s, const uint32_t type, const purr_player_id *to, const uint32_t count,
                                            const uint8_t *data, const uint32_t size)
{
    purr_client *c = s ? s->client : NULL;
    if (!c || c->watches || c->player < 0 || c->state != PURR_SESSION_CONNECTED || !(c->consensus ? c->welcomed : c->loaded))
        return PURR_PACKET_NO_MATCH;
    if (size > PURR_PACKET_BYTES) return PURR_PACKET_TOO_BIG;
    if (c->consensus && !c->relay_packets) return PURR_PACKET_NO_RELAY;
    if (to && !count) return PURR_PACKET_SENT;
    const purr_packet_result counted = purr_packet_count(&s->packets.counts, type, size, c->now);
    if (counted != PURR_PACKET_SENT) return counted;
    if (c->consensus) {
        consensus_send_packet(c, type, to, count, data, size);
        return PURR_PACKET_SENT;
    }
    // The host's own: its server is here, and over the loopback would pass it on an update later. A tick that runs beside
    // the frame meanwhile has the world alone, nothing of the connections (tick_run)
    connection *here = s->server && !s->shards && (uint32_t)c->player < s->server->players ? &s->server->connections[c->player] : NULL;
    if (here && !(here->used && here->local && here->greeted)) here = NULL;
    uint32_t next = 0;
    do {
        // Whom it's for, as many as one datagram names: a match of thousands may need another for the rest
        uint8_t names[PACKET_TO_BYTES];
        purr_writer named = {names, sizeof names, 0, false, false};
        uint32_t n = 0;
        for (; to && next < count && named.size + 5u <= sizeof names; next++) {
            if (!to[next].id || to[next].id > c->players || to[next].id == (uint32_t)c->player + 1u) continue;
            purr_write_varint(&named, to[next].id - 1u);
            n++;
        }
        if (to && !n) continue;
        uint8_t packet[PURR_NET_MTU];
        purr_writer w = {packet, sizeof packet, 0, false, false};
        authenticated_header(&w, MSG_PACKET, c->cookie, c->nonce);
        const uint32_t head = w.size;
        purr_write_u32(&w, type);
        purr_write_varint(&w, n);
        purr_write_bytes(&w, names, named.size);
        purr_write_bytes(&w, data, size);
        if (here) {
            purr_reader r = {packet, w.size, head, false};
            on_packet(s->server, here, &r);
        } else send_packet(&c->desc.transport, c->desc.server, &w, &c->traffic);
    } while (to && next < count);
    return PURR_PACKET_SENT;
}

const purr_game *purr_session_game(const purr_session *s)
{
    return s->desc.game;
}

void purr_session_share(purr_session *s, const bool on)
{
    if (!s || s->sharing == on) return;
    s->sharing = on;
    if (on) return;
    for (uint32_t i = 0; s->server && i < s->server->players; i++) share_free(&s->server->connections[i].share);
    if (s->client) share_free(&s->client->share);
    for (uint32_t i = 0; s->client && s->client->seats && i < CONSENSUS_PLAYERS; i++) share_free(&s->client->seats[i]);
    free(s->shared);
    s->shared = NULL;
}

// The stream with player `player`'s machine on the server or in a room with no host, or with the server (0) on a client:
// NULL with nobody there
static share_stream *share_with(const purr_session *s, const uint32_t player)
{
    if (!s || !s->sharing || s->shards) return NULL;
    if (!s->server) {
        purr_client *c = s->client;
        if (c && c->consensus) return consensus_tool(c, player);
        return !player && c && c->welcomed && c->state != PURR_SESSION_OFFLINE ? share_of(&c->share, c->nonce) : NULL;
    }
    if (!player || player > s->server->players) return NULL;
    connection *c = &s->server->connections[player - 1u];
    return c->used && c->greeted && !c->local ? share_of(&c->share, c->nonce) : NULL;
}

uint32_t purr_session_share_peers(const purr_session *s, uint32_t *players, const uint32_t capacity)
{
    uint32_t count = 0;
    if (purr_session_hostless(s)) {
        const uint64_t others = s->sharing ? consensus_others(s->client) : 0u;
        for (uint32_t i = 0; i < CONSENSUS_PLAYERS; i++) {
            if (!(others & consensus_bit(i))) continue;
            if (count < capacity) players[count] = i + 1u;
            count++;
        }
        return count;
    }
    for (uint32_t i = 1; s && s->server && i <= s->server->players; i++) {
        if (!share_with(s, i)) continue;
        if (count < capacity) players[count] = i;
        count++;
    }
    return count;
}

bool purr_session_share_send(purr_session *s, const uint32_t player, const uint8_t *data, const uint32_t size)
{
    share_stream *to = share_with(s, player);
    return to && data && size && size <= (player ? PURR_SHARE_BYTES : PURR_SHARE_ANSWER_BYTES)
        && share_put(&to->out, &to->out_size, &to->out_room, data, size);
}

bool purr_session_share_reaches(const purr_session *s, const uint32_t player)
{
    return share_with(s, player) != NULL;
}

bool purr_session_share_waits(const purr_session *s, const uint32_t player)
{
    const share_stream *to = share_with(s, player);
    return to && to->out_size;
}

const uint8_t *purr_session_share_next(purr_session *s, uint32_t *player, uint32_t *size)
{
    if (!s) return NULL;
    free(s->shared);
    s->shared = NULL;
    const uint32_t players = s->server ? s->server->players : purr_session_hostless(s) ? CONSENSUS_PLAYERS : 0u;
    for (uint32_t i = 0; i <= players; i++) {
        share_stream *from = share_with(s, i);
        if (!from || !share_take(from, &s->shared, size)) continue;
        *player = i;
        return s->shared;
    }
    return NULL;
}

double purr_session_until_tick(const purr_session *s)
{
    const double now = s->last_now - s->paused; // The match's time at the last update
    const purr_server *server = s->server;
    const purr_client *c = s->client;
    // This machine's player ticks right after its server: the server's clock
    if (server && server->started && !server->ended) return until_next(server->clock_start, server->desc.tick_rate, now);
    if (!server && c && c->loaded) {
        const double left = until_next(c->clock_start, c->tick_rate, now);
        if (c->clock_slow <= 0.0) return left;
        // update_client will move the boundary while we sleep. Account for
        // that once, including a slowdown ending before the tick is due.
        const double share = c->clock_recover ? CLOCK_RECOVER : CLOCK_SLOW;
        const double extra = left * share / (1.0 - share);
        return left + (extra < c->clock_slow ? extra : c->clock_slow);
    }
    uint32_t rate = server ? server->desc.tick_rate : c && c->tick_rate ? c->tick_rate : s->desc.tick_rate;
    if (!rate) rate = s->desc.game->tick_rate ? s->desc.game->tick_rate : 60u;
    return 1.0 / (double)rate;
}

bool purr_session_waiting(const purr_session *s)
{
    return s && s->server && !s->server->started && !s->server->ended;
}

const void *purr_session_world(const purr_session *s)
{
    const void *world = s->client ? purr_client_world(s->client) : NULL;
    return world || !s->stale ? world : purr_client_world(s->stale); // The last one, while the match changes hands
}

void purr_session_keep_differences(purr_session *s, const bool on)
{
    if (!s) return;
    s->keep_differences = on;
    if (s->client) purr_client_keep_differences(s->client, on);
}

bool purr_session_difference_of(purr_session *s, purr_client_difference *out)
{
    if (out) *out = (purr_client_difference){0};
    if (!s || !s->client) return false;
    purr_client_keep_differences(s->client, s->keep_differences); // A client made since it was said
    return purr_client_difference_of(s->client, out);
}

float purr_session_ease_seconds(const purr_session *s)
{
    return s && s->client ? purr_client_ease_seconds(s->client) : (float)EASE_MOST;
}

purr_view_worlds purr_session_view(const purr_session *session)
{
    purr_session *s = (purr_session *)(uintptr_t)session; // It keeps which update the views were taken after
    if (s->client) {
        // With ticks beside the frame, the views are of the moment of the update they were last taken
        // after: every tick due by then was begun by then, and has ended by now (purr_session_update)
        s->client->view_behind = alongside(s);
        if (s->client->view_behind) {
            const double t = s->last_now - s->paused;
            if (t != s->view_taken) {
                s->view_shown = s->view_taken;
                s->view_taken = t;
            }
            s->client->view_now = s->view_shown;
        }
        const purr_view_worlds view = purr_client_view(s->client);
        if (view.current) return view;
    }
    if (s->stale) return (purr_view_worlds){.current = purr_client_world(s->stale), .alpha = 1.0f,
        .verified = purr_client_verified_world(s->stale), .verified_alpha = 1.0f, .verified_tick = s->stale->verified};
    return (purr_view_worlds){0};
}

const void *purr_session_over(const purr_session *s)
{
    return s && !s->client && !s->stale ? s->over : NULL;
}

void purr_session_set_alongside(purr_session *s, const bool on)
{
    if (!s) return;
    if (!on) settle(s);
    s->desc.alongside = on;
}

uint64_t purr_session_alongside_ns(const purr_session *s, uint32_t *ended)
{
    const purr_server *server = s ? s->server : NULL;
    if (ended) *ended = server ? server->flights : 0u;
    return server ? server->landed_ns : 0u;
}

purr_event_log *purr_session_events(purr_session *s)
{
    s->heard.taken = true; // From now on its clients' ticks record what they send
    return &s->heard;
}

void purr_session_hears_verified(purr_session *s, const bool hears)
{
    s->heard.unconfirmed = !hears;
}

uint32_t purr_session_views(const purr_session *s, purr_view_worlds *out, uint32_t *shards, const uint32_t capacity)
{
    return s->shard_client ? purr_shard_client_views(s->shard_client, out, shards, capacity) : 0u;
}

void purr_session_watch(purr_session *s, const purr_shard_box *area)
{
    s->watching = area != NULL;
    if (area) s->watch = *area;
}

void purr_session_mark_presented(purr_session *s)
{
    if (s->shard_client) purr_shard_client_mark_presented(s->shard_client);
    if (s->client && s->client->loaded) purr_client_mark_presented(s->client);
    else if (s->stale && s->desc.correct_views) {
        s->stale->presented = true;
        s->stale->presented_tick = s->stale->ahead;
        s->stale->presented_previous = false;
        s->stale->presented_alpha = 1.0f;
    }
}

const void *purr_session_server_world(const purr_session *s)
{
    return s->server ? purr_server_world(s->server) : NULL;
}

purr_server *purr_session_server(purr_session *s)
{
    settle(s); // What the host reads or changes of it is as it is after the tick that's running
    return s->server;
}

purr_session_status purr_session_status_of(const purr_session *s)
{
    purr_session_status status = {0};
    if (s->client) status.client = purr_client_status_of(s->client);
    else if (!s->stale && s->gone) { // In no match: why the last one ended, as its Disconnected said
        const uint32_t at = (s->gone - 1u) % PURR_SESSION_GONE;
        status.client.reason = s->gone_of[at].reason;
        memcpy(status.client.message, s->gone_of[at].message, sizeof status.client.message);
    }
    if (s->stale && status.client.state != PURR_SESSION_CONNECTED) { // Changing hands: the same player, connecting
        status.client.state = PURR_SESSION_CONNECTING;
        status.client.player = purr_player_from_index(s->stale->player);
    }
    status.disconnects = s->gone;
    status.server = s->server != NULL || s->shards != NULL;
    status.open = s->open;
    status.skipped = s->paused;
    traffic t = s->traffic;
    const traffic client = client_traffic(s);
    const traffic *live[] = {s->server ? &s->server->traffic : NULL, &client, s->stale ? &s->stale->traffic : NULL};
    for (int i = 0; i < 3; i++) {
        if (!live[i]) continue;
        t.sent += live[i]->sent;
        t.received += live[i]->received;
    }
    status.sent_bytes = t.sent;
    status.received_bytes = t.received;
    return status;
}

bool purr_session_next_event(purr_session *s, purr_session_event *event)
{
    if (s->event_count == 0) return false;
    *event = s->events[0];
    memmove(s->events, s->events + 1, (s->event_count - 1u) * sizeof s->events[0]);
    s->event_count--;
    return true;
}

const char *purr_session_next_gone(const purr_session *s, uint32_t *heard, purr_disconnect_reason *reason)
{
    if (*heard > s->gone) *heard = 0u; // Counted of another session
    if (*heard == s->gone) return NULL;
    if (s->gone - *heard > PURR_SESSION_GONE) *heard = s->gone - PURR_SESSION_GONE;
    const uint32_t at = (*heard)++ % PURR_SESSION_GONE;
    if (reason) *reason = s->gone_of[at].reason;
    return s->gone_of[at].message;
}

bool purr_session_next_player(const purr_session *s, purr_session_came *heard, purr_player_id *player, bool *joined)
{
    const purr_client *c = s->client;
    if (!c || c->game->shards) return false; // (A player there is on a shard as this machine's own is: not in or out of the match)
    if (heard->match != c->made) {
        heard->match = c->made;
        heard->count = c->came_count;
        while (heard->count && c->came_count - heard->count < PURR_SESSION_CAME
               && c->came[(heard->count - 1u) % PURR_SESSION_CAME].tick >= c->verified) heard->count--;
    }
    if (c->came_count - heard->count > PURR_SESSION_CAME) heard->count = c->came_count - PURR_SESSION_CAME;
    const uint32_t at = heard->count % PURR_SESSION_CAME;
    if (heard->count == c->came_count || c->came[at].tick >= c->verified) return false; // (A host's tick may still run)
    heard->count++;
    *player = purr_player_from_index((int32_t)c->came[at].player);
    *joined = c->came[at].joined;
    return true;
}

const void *purr_session_confirmed_world(const purr_session *s)
{
    const purr_client *c = s->client && s->client->loaded ? s->client : s->stale;
    return c ? purr_client_verified_world(c) : NULL;
}

void purr_session_end(purr_session *s)
{
    if (!s->server) return;
    settle(s);
    // Its goodbyes say the match ended, and so does its transports' `end`
    s->server->ended = true;
    tear_down(s);
    push_event(s, (purr_session_event){.kind = PURR_SESSION_DISCONNECTED_EVENT, .reason = PURR_DISCONNECT_ENDED});
}

void purr_session_set_room(purr_session *s, const char *code, const char *key)
{
    if (!s->server) return;
    snprintf(s->server->room_code, sizeof s->server->room_code, "%s", code ? code : "");
    snprintf(s->server->room_key, sizeof s->server->room_key, "%s", key ? key : "");
}

bool purr_session_changing_hands(const purr_session *s)
{
    return s && s->stale;
}

bool purr_session_migrating(const purr_session *s, char code[PURR_ROOM_CODE_LENGTH + 1], char key[PURR_ROOM_KEY_LENGTH + 1])
{
    if (!s->migrating) return false;
    memcpy(code, s->stale->handover.code, PURR_ROOM_CODE_LENGTH + 1);
    memcpy(key, s->stale->handover.key, PURR_ROOM_KEY_LENGTH + 1);
    return true;
}

void purr_session_take_over(purr_session *s, const purr_transport network, const double now)
{
    if (!s->migrating || s->desc.game->client_state || s->desc.game->stored || (s->stale && (s->stale->game->client_state || s->stale->game->stored))) {
        if (network.close) network.close(network.self);
        return;
    }
    // The players in the match come back to it, but the last server's own
    const purr_client *old = s->stale;
    const handover *h = &old->handover;
    resumed at = resumed_at(h, old->verified);
    if (h->own) {
        purr_players_remove(&at.joining, h->own - 1u);
        if (purr_players_has(&at.players, h->own - 1u)) {
            purr_players_remove(&at.players, h->own - 1u);
            purr_players_add(&at.leaving, h->own - 1u);
        }
    }
    s->migrating = false; // Views see the last world until the server's arrives
    start_clock(s, now);
    s->loopback = purr_loopback_create(1);
    if (!s->loopback) {
        if (network.close) network.close(network.self);
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    purr_loopback_set_time(s->loopback, now);
    const purr_server_desc server = {
        .game = s->desc.game,
        .tick_rate = old->tick_rate, // The match's, whatever this machine's build says
        .timeout = s->desc.timeout,
        .transports = {purr_loopback_endpoint(s->loopback, 1), around(s, network, true, (purr_address){0})},
        .local_first = true,
        .local_number = s->own_number,
        .wait_for_first = true,
        .world = world_at(old, old->verified),
        .players = at.players,
        .joining = at.joining,
        .leaving = at.leaving,
        .replaced = at.replaced,
        .digests = h->digests,
        .identities = (const uint8_t (*)[32])h->identities,
        .banned = h->banned,
        .ban_messages = (const char (*)[PURR_MESSAGE_BYTES])h->ban_messages,
        .closed = !h->open,
        .entropy = s->desc.entropy,
        .identity_user = s,
        .identity = (s->desc.identity || h->identities) ? session_identity : NULL,
        .jobs = s->desc.jobs,
        .io = s->desc.io,
    };
    s->server = purr_server_create(&server, now); // Closes `network` if it can't be made
    session_accounts(s->server, h);
    if (s->server) purr_session_set_room(s, h->code, h->key);
    const purr_client_desc client = {
        .game = s->desc.game,
        .transport = purr_loopback_endpoint(s->loopback, 2),
        .server = purr_loopback_address(1),
        .sample = s->desc.sample,
        .user = s->desc.user,
        .lead = 0,
        .cookie = s->cookie, // This machine's player, as it was
        .jobs = s->desc.jobs,
        .base = server.world, // What its server goes on from: nothing to send
        .guess_seconds = s->desc.guess_seconds,
        .correct_views = s->desc.correct_views,
        .events = &s->heard,
    };
    s->client = s->server ? purr_client_create(&client, now) : NULL;
    if (!s->client) {
        tear_down(s);
        purr_session_fail(s, PURR_DISCONNECT_FAILED);
        return;
    }
    s->client->mirror = s->server; // Its worlds are the server's, as a match started here
    s->server->mirrors_local = true;
    s->client->commands = s->stale->commands;
    s->stale->commands = (command_queue){0};
    s->client->commands_rebase = true;
    s->open = h->open;
    s->last_state = PURR_SESSION_CONNECTING;
    record_server(s);
}

// A client's build changed with the same layout: it goes on as it is
static void client_set_game(purr_client *c, const purr_game *game)
{
    const bool another = c->consensus && memcmp(purr_game_simulation(c->game), purr_game_simulation(game), 32) != 0;
    const bool comparing = c->repair_candidate || c->repair_candidate_world
        || ((c->receiving || c->answered) && c->snapshot_kind >= SEND_CLIENT_HASHES);
    if (comparing) {
        c->got_number = c->snapshot_number;
        stop_receiving(c);
        c->answered = false;
        c->repair_tick = 0;
        c->repair_stream = false;
        c->need_snapshot = true;
    }
    drop_taken(c); // Loaded by the last build's code
    anew_drop(c);  // What its ticks beside recorded too
    for (uint32_t i = 0; c->game->share_filters && i < c->ring; i++) c->game->share_filters(c->worlds[i], NULL); // ...and what its filters said
    forget_born(c);
    c->desc.game = game;
    c->game = game;
    // What the last build recorded is laid out its own way: the ticks it ran
    // and this one confirms as they were tell the handlers nothing
    purr_hearing_rebuilt(&c->hearing);
    if (c->consensus && c->state != PURR_SESSION_OFFLINE) consensus_rebuilt(c, game, another);
    else if (!c->consensus && purr_game_hears_early(game) != (c->early != NULL)) early_start(c);
}

static void stop_recipient_comparisons(purr_server *s)
{
    for (uint32_t i = 0; i < s->players; i++) {
        connection *c = &s->connections[i];
        if (!c->repair_base) continue;
        stop_sending(s, c); // Release worlds using the old build's callbacks.
        c->repair_pending = 0;
        if (c->used) start_snapshot(s, c);
    }
}

uint8_t *purr_session_save_shards(const purr_session *s, uint32_t *size, uint64_t *cookie)
{
    if (!s->shards || !s->client || !purr_shards_quiet(s->shards)) return NULL;
    *cookie = purr_client_status_of(s->client).cookie;
    return purr_shards_save(s->shards, size);
}

void purr_session_start_shards_from(purr_session *s, const uint8_t *data, const uint32_t size, const uint64_t cookie,
                                    const double now)
{
    purr_session_leave_for_another(s);
    start_clock(s, now);
    start_shards(s, NULL, data, size, cookie, now);
}

struct purr_shards *purr_session_shards(const purr_session *s)
{
    return s->shards;
}

bool purr_session_hostless(const purr_session *s)
{
    return s->client && s->client->consensus && s->client->state != PURR_SESSION_OFFLINE;
}

bool purr_session_comes_late(const purr_session *s)
{
    return purr_session_hostless(s) && s->client->consensus->missed;
}

bool purr_session_can_reload(const purr_session *s)
{
    if (purr_session_hostless(s)) return false; // Everyone in it has to agree first (purr_session_rebuild)
    settle((purr_session *)(uintptr_t)s); // A tick beside the frame runs the old build's code: it ends first
    return !s->shards || purr_shards_quiet(s->shards);
}

const char *purr_session_rebuild_refusal(const purr_session *s, const purr_game *next)
{
    if (!purr_session_hostless(s) || !s->client->consensus->early || purr_game_hears_early(next)) return NULL;
    // The relay goes on telling them, and whoever comes back with this build would be refused (consensus_welcome)
    return "it turns Early Inputs off, and a room keeps that setting as it was opened";
}

bool purr_session_rebuild(purr_session *s, const purr_game *next)
{
    if (!purr_session_hostless(s)) return purr_session_can_reload(s);
    if (purr_session_rebuild_refusal(s, next)) return false;
    purr_client *c = s->client;
    consensus_client *room = c->consensus;
    if (consensus_takes(c, next)) return true;
    const uint8_t *simulation = purr_game_simulation(next);
    if (room->agreed || room->takes_back || !memcmp(simulation, purr_game_simulation(c->game), 32)) return false;
    if (!room->offers || memcmp(room->offer, simulation, 32)) {
        memcpy(room->offer, simulation, 32);
        room->offers = true;
        room->offered = 0;
    }
    return false;
}

bool purr_session_rebuild_take_back(purr_session *s)
{
    if (!purr_session_hostless(s)) return true;
    consensus_client *room = s->client->consensus;
    if (room->agreed) return false;
    if (room->offers && !room->takes_back && room->offered) {
        memset(room->offer, 0, sizeof room->offer);
        room->takes_back = true;
        room->offered = 0;
        return false;
    }
    if (room->takes_back && (!room->offered || room->received[s->client->player] < room->offered_as)) return false;
    room->offers = room->takes_back = false;
    return true;
}

purr_rebuild_wait purr_session_rebuild_wait_of(const purr_session *s)
{
    purr_rebuild_wait wait = {0};
    if (!purr_session_hostless(s)) return wait;
    const purr_client *c = s->client;
    const consensus_client *room = c->consensus;
    for (uint32_t p = 0; p < room->players; p++) {
        const uint64_t bit = consensus_bit(p);
        if ((int32_t)p == c->player || !(room->active & bit)) continue;
        const bool ready = (room->told & bit) != 0;
        if (room->offers && !room->takes_back && !(ready && !memcmp(room->readied[p], room->offer, 32))) wait.without |= bit;
        if (ready && memcmp(room->readied[p], purr_game_simulation(c->game), 32)
            && !(room->offers && !memcmp(room->readied[p], room->offer, 32))) wait.with |= bit;
    }
    return wait;
}

purr_room_edits_state purr_session_room_edits(const purr_session *s, uint64_t *without)
{
    if (without) *without = 0;
    if (!purr_session_hostless(s) || s->desc.edits.as != PURR_ROOM_EDITS_MADE || !s->desc.edits.apply) return PURR_ROOM_EDITS_NONE;
    const purr_client *c = s->client;
    const consensus_client *room = c->consensus;
    if (!c->welcomed || !c->loaded || c->state != PURR_SESSION_CONNECTED || room->finished || room->agreed) return PURR_ROOM_EDITS_WAIT;
    const uint64_t mine = consensus_bit((uint32_t)c->player), missing = room->active & ~room->edits->told;
    if (without) *without = missing & ~mine;
    if (missing & ~mine) return PURR_ROOM_EDITS_OTHERS;
    return (room->active & mine) && !missing ? PURR_ROOM_EDITS_OPEN : PURR_ROOM_EDITS_WAIT;
}

bool purr_session_room_edit(purr_session *s, const uint64_t key, const uint8_t *data, const uint32_t size)
{
    return data && size && size <= PURR_ROOM_EDIT_BYTES && purr_session_room_edits(s, NULL) == PURR_ROOM_EDITS_OPEN &&
           consensus_edit_add(s->client, key, data, size);
}

const uint8_t *purr_session_room_edit_waits(const purr_session *s, const uint32_t index, uint32_t *size)
{
    if (!purr_session_hostless(s) || index >= s->client->consensus->edits->count) return NULL;
    const consensus_edit *edit = &s->client->consensus->edits->mine[index];
    *size = edit->size;
    return edit->data;
}

void purr_session_set_game(purr_session *s, const purr_game *game)
{
    if (s->client && s->client->consensus) {
        if (game == s->desc.game) return;
        if (!purr_session_hostless(s)) tear_down(s); // The match ended here, and what's left of it is the old build's
        else if (!consensus_takes(s->client, game))
            purr_session_fail_message(s, PURR_DISCONNECT_FAILED, "The simulation changed. Join a room with the same build.");
    }
    settle(s);
    if (s->server) {
        discard_preparation(s->server);
    }
    if (s->client) {
        purr_preparation_free(s->client->preparation);
        s->client->preparation = NULL;
        purr_event_log_clear(&s->client->preparation_events);
    }
    if (game != s->desc.game) { // The old build's
        consensus_world_free(s->desc.game, &s->kept);
        drop_over(s);
    }
    s->desc.game = game;
    // A sharded match's every shard and every shard this machine follows, at once
    for (uint32_t i = 0; s->shards && i < purr_shards_count(s->shards); i++) {
        purr_server *server = purr_shards_server(s->shards, i);
        if (!server) continue;
        stop_recipient_comparisons(server);
        forget_events(server);
        server->desc.game = game;
        server->game = game;
        forget_last_inputs(server);
    }
    if (s->shards) purr_shards_rebuilt(s->shards, game, false);
    for (uint32_t i = 0; s->shard_client && i < purr_shard_client_room(s->shard_client); i++) {
        purr_client *c = purr_shard_client_session(s->shard_client, i);
        if (c && c != s->client) client_set_game(c, game);
    }
    if (s->shard_client) purr_shard_client_rebuilt(s->shard_client, game);
    if (s->stale) {
        s->stale->desc.game = game;
        s->stale->game = game;
    }
    if (s->server) {
        stop_recipient_comparisons(s->server);
        forget_events(s->server);
        s->server->desc.game = game;
        s->server->game = game;
        forget_last_inputs(s->server);
    }
    if (s->client) client_set_game(s->client, game);
    purr_event_log_clear(&s->heard);
}

void purr_session_set_view_corrector(purr_session *s, const purr_view_correct_fn correct_views)
{
    s->desc.correct_views = correct_views;
    purr_client *clients[] = {s->client, s->stale};
    for (uint32_t i = 0; i < 2u; i++) {
        purr_client *c = clients[i];
        if (!c) continue;
        discard_view_correction(c);
        c->presented = false;
        c->desc.correct_views = correct_views;
    }
}

// What a new layout needs, made before anything changes, so running out of
// memory or a world that can't be carried over leaves the session as it was.
typedef struct server_migration {
    void *world;
    uint8_t *frame;
    uint8_t *input;
    uint8_t *packed;
    uint8_t *server_last;
    uint8_t *scratch;
    uint8_t **inputs; // Each player's: as many as the game takes
    uint32_t players;
} server_migration;

typedef struct client_migration {
    void **worlds;
    uint8_t *input;
    uint8_t *scratch;
    uint8_t *inputs;
} client_migration;

static void discard_server_migration(const purr_game *g, server_migration *m)
{
    free_world(g, m->world);
    free(m->world);
    free(m->frame);
    free(m->input);
    free(m->packed);
    free(m->server_last);
    free(m->scratch);
    for (uint32_t i = 0; m->inputs && i < m->players; i++) free(m->inputs[i]);
    free(m->inputs);
}

static void discard_client_migration(const purr_client *c, const purr_game *g, client_migration *m)
{
    for (uint32_t i = 0; m->worlds && i < c->ring; i++) {
        free_world(g, m->worlds[i]);
        free(m->worlds[i]);
    }
    free(m->worlds);
    free(m->input);
    free(m->scratch);
    free(m->inputs);
}

static bool prepare_server(const purr_server *s, const purr_game *g, const purr_migrate_fn migrate, void *user,
                           server_migration *m)
{
    // A build that takes another number of players keeps its inputs, and the
    // server's after them, elsewhere in its world: the match starts over
    if (purr_game_players(g) != s->players || !frame_capacity(g)) return false;
    const uint32_t bytes = g->max_input_bytes ? g->max_input_bytes : 1u;
    m->players = s->players;
    m->inputs = calloc(s->players, sizeof *m->inputs);
    m->world = calloc(1, g->world_size);
    m->frame = malloc(2u * (size_t)frame_capacity(g));
    m->input = calloc(1, (size_t)g->input_size + g->max_input_bytes + 1u);
    m->packed = malloc((size_t)g->max_input_bytes + 1u);
    m->server_last = malloc((size_t)g->max_input_bytes + 1u);
    m->scratch = calloc(1, scratch_size(g));
    bool ok = m->inputs && m->world && m->frame && m->input && m->packed && m->server_last && m->scratch;
    for (uint32_t i = 0; ok && i < s->players; i++) {
        if (!s->connections[i].used) continue;
        m->inputs[i] = malloc((size_t)(s->w.inputs + 1u) * bytes);
        ok = m->inputs[i] != NULL;
    }
    return ok && migrate(user, s->world, m->world);
}

// Inputs sent for ticks to come were packed for the old layout: the players'
// last ones stand for them until new ones arrive.
static void commit_server(purr_server *s, const purr_game *g, server_migration *m)
{
    let_go_settle(s); // The old build's code lets it go
    for (uint32_t i = 0; i < s->w.history; i++) {
        free_world(s->game, s->frames[i].world);
        free(s->frames[i].world);
        s->frames[i].world = NULL;
    }
    clear_commands(&s->own); // Wire bytes describe the old layout, here and below
    bool *sending = purr_alloc_zeroed(s->players, sizeof *sending); // The old build's transfers start again
    for (uint32_t i = 0; i < s->players; i++) {
        sending[i] = s->connections[i].used
            && (s->connections[i].sending || s->connections[i].making || s->connections[i].whole_wanted);
        if (sending[i]) stop_sending(s, &s->connections[i]);
        clear_commands(&s->connections[i].commands);
        stop_upload(&s->connections[i]);
        stop_download(&s->connections[i]);
        s->connections[i].upload_done = 0;
        s->connections[i].upload_done_acked = 0;
        s->connections[i].upload_done_acked_pub = 0;
        connection *c = &s->connections[i];
        for (uint32_t k = 0; c->client_frames && k < s->w.history; k++) {
            free(c->client_frames[k].data);
            purr_event_log_free(&c->client_frames[k].events);
        }
        free(c->client_frames);
        c->client_frames = c->used && g->client_state ? calloc(s->w.history, sizeof *c->client_frames) : NULL;
        if (c->used && g->client_state && !c->client_frames) purr_out_of_memory();
        c->verified_kept = false;
        free_world(s->game, c->verified_world);
        free(c->verified_world);
        c->verified_world = NULL;
        c->repair_requested = c->repair_burst = 0;
        c->repair_pending = 0;
        c->repair_stream_until = 0.0;
        c->repair_gap = c->repair_streamed = 0;
    }
    free_published(s);
    // Messages still waiting to be published go again under the new build: their bytes aren't its layout's
    for (uint32_t i = 0; i < s->injected_count; i++) s->injected[i].published = 0;
    free_world(s->game, s->world);
    free(s->world);
    free(s->frame);
    free(s->input);
    free(s->packed);
    free(s->server_last);
    free(s->scratch);
    free_server_tick_scratch(s);
    free(s->start); // The old build's, which starting the new one wouldn't make
    s->start = NULL;
    s->start_kind = START_UNKNOWN;
    s->world = m->world;
    s->frame = m->frame;
    s->input = m->input;
    s->packed = m->packed;
    s->server_last = m->server_last;
    s->scratch = m->scratch;
    forget_last_inputs(s);
    early_forget(s);
    forget_events(s);
    s->game = g;
    s->desc.game = g;
    for (uint32_t i = 0; i < s->players; i++) {
        connection *c = &s->connections[i];
        if (!c->used) continue;
        free(c->inputs);
        c->inputs = m->inputs[i];
        m->inputs[i] = NULL;
        for (uint32_t k = 0; k < s->w.inputs; k++) c->input_tick[k] = UINT32_MAX;
        c->newest_input = s->tick;
        c->sent_input = false;
        c->waited_known = false;
        c->waited_acked_valid = false;
        if (c->said_marks) memset(c->said_marks, 0, SAID_KEPT * sizeof *c->said_marks);
        if (sending[i]) start_snapshot(s, c);
    }
    free(sending);
}

static bool prepare_client(const purr_client *c, const purr_game *g, const purr_migrate_fn migrate, void *user,
                           client_migration *m)
{
    if (purr_game_players(g) != c->players || !frame_capacity(g)) return false; // Incompatible input layout
    const uint32_t bytes = g->max_input_bytes ? g->max_input_bytes : 1u;
    m->worlds = calloc(c->ring, sizeof *m->worlds);
    bool ok = m->worlds != NULL;
    for (uint32_t i = 0; ok && i < c->ring; i++) {
        m->worlds[i] = calloc(1, g->world_size);
        ok = m->worlds[i] != NULL;
    }
    m->input = calloc(1, (size_t)g->input_size + 1u);
    m->scratch = calloc(1, scratch_size(g));
    ok = ok && m->input && m->scratch;
    if (ok && c->frames) {
        m->inputs = malloc((size_t)c->w.inputs * bytes);
        ok = m->inputs != NULL;
    }
    return ok && (!c->loaded || !migrate || migrate(user, world_at(c, c->verified), m->worlds[c->verified % c->ring]));
}

// It goes on from the verified world: the ticks it predicted, and its inputs
// for them, were the old build's.
static void commit_client(purr_client *c, const purr_game *g, client_migration *m)
{
    reset_view_correction(c);
    finish_view_correction(c);
    free_view_correction_spares(c);
    const bool room = c->consensus && c->state != PURR_SESSION_OFFLINE;
    const bool another = room && memcmp(purr_game_simulation(c->game), purr_game_simulation(g), 32) != 0;
    if (room) consensus_drop_retained(c);
    const bool changed = c->game->hash != g->hash;
    clear_commands(&c->commands); // Another layout has no translation of pending wire values
    stop_upload_client(c);
    free_downloads(c);
    for (uint32_t i = 0; i < c->ring; i++) {
        free_world(c->game, c->worlds[i]);
        free(c->worlds[i]);
    }
    free(c->worlds);
    anew_free(c);
    c->worlds = m->worlds;
    free_world(c->game, c->replay_work);
    free(c->replay_work);
    c->replay_work = NULL;
    free_world(c->game, c->near_kept);
    free(c->near_kept);
    c->near_kept = NULL;
    drop_differences(c);
    c->skipped_from = c->skipped_to = 0u;
    c->miss_streak = 0u;
    c->stale_pending = false;
    c->stale_ticks = 0u;
    free(c->input);
    c->input = m->input;
    forget_owed(c, c->verified);
    free(c->scratch);
    c->scratch = m->scratch;
    if (c->frames) {
        free(c->inputs);
        c->inputs = m->inputs;
        for (uint32_t i = 0; i < c->w.inputs; i++) c->input_tick[i] = UINT32_MAX;
        c->sampled_from = c->sampled; // None of them is left
    }
    c->echo_valid = c->echo_has_input_base = false;
    c->got_acked = c->got_sent_number = c->got_seen_number = 0;
    c->download_acked = c->download_sent_whole = c->download_seen_whole = 0;
    c->client_sent_size = c->client_sent_read_at = 0;
    c->early_count = c->early_number = 0;
    stop_receiving(c); // A world it was receiving is the old build's: the server sends it again
    drop_base(c);      // ...and so is the one it would have built it from
    drop_had(c);       // ...and the one it had: every entity of its first world is heard
    drop_taken(c);     // ...and the last projection it took
    purr_hearing_rebuilt(&c->hearing); // ...and what its ticks sent, as its handlers heard it
    c->game = g;
    c->desc.game = g;
    early_start(c); // (Those that came are the old build's)
    arrivals_free(c);
    c->repair_tick = 0;
    c->repair_stream = false;
    if (g->client_state && c->loaded) c->need_snapshot = true;
    if (changed && c->loaded && !room && g->command && g->command_sequence) {
        // The server can already have processed an old command that this
        // client's verified world lacks. Read its watermark before assigning
        // another sequence, rather than accidentally reusing that request ID.
        c->commands_need_world = true;
        c->need_snapshot = true;
    }
    if (c->loaded) {
        c->ahead = c->verified;
        arrivals_start(c, c->verified);
        c->let_go = c->input_guessed = c->far_from = c->far_carry = UINT32_MAX;
        c->first_tick = c->verified; // Views don't blend from the old build's world
        c->verified_view = (double)c->verified;
        c->presented_view = (purr_view_time){0};
    }
    if (room) {
        c->prepared_count = 0; // What said a scene is prepared may be among the commands dropped: said again
        consensus_rebuilt(c, g, another);
    }
}

// This machine's own player takes its server's world as it is now, which is
// what it would come to.
static void take_server_world(purr_client *c, const purr_server *s)
{
    anew_drop(c);
    c->early_count = c->early_number = 0;
    if (c->game->client_state && !c->mirror) {
        uint32_t size;
        uint8_t *bytes = c->game->client_state(s->world, purr_player_from_index(c->player), &size);
        const bool ok = bytes && c->game->load_client_state(world_at(c, s->tick), bytes, size);
        free(bytes);
        if (!ok) { c->need_snapshot = true; return; }
    } else {
        c->game->copy_world(world_at(c, s->tick), s->world);
    }
    forget_owed(c, s->tick);
    c->verified = s->tick;
    c->ahead = s->tick;
    arrivals_start(c, s->tick);
    c->far_drawn_update = 0;
    c->let_go = c->input_guessed = c->far_from = c->far_carry = UINT32_MAX;
    c->first_tick = s->tick;
    c->verified_view = (double)s->tick;
    c->presented_view = (purr_view_time){0};
    c->commands_need_world = false;
    c->need_snapshot = false;
    c->repair_tick = 0;
    c->repair_stream = false;
}

// A sharded match: every shard's server here and every shard this machine
// follows, carried over together, or none of them
static bool migrate_shards(purr_session *s, const purr_game *game, const purr_migrate_fn migrate, void *user)
{
    if (s->shards && !purr_shards_quiet(s->shards)) return false; // What's on its way is the old build's (purr_session_can_reload)
    const uint32_t servers = s->shards ? purr_shards_count(s->shards) : 0u;
    const uint32_t clients = s->shard_client ? purr_shard_client_room(s->shard_client) : 0u;
    server_migration *sm = calloc(servers ? servers : 1u, sizeof *sm);
    client_migration *cm = calloc(clients ? clients : 1u, sizeof *cm);
    bool ok = sm && cm;
    for (uint32_t i = 0; ok && i < servers; i++) {
        purr_server *server = purr_shards_server(s->shards, i);
        if (server) ok = prepare_server(server, game, migrate, user, &sm[i]);
    }
    for (uint32_t i = 0; ok && i < clients; i++) {
        purr_client *c = purr_shard_client_session(s->shard_client, i);
        // One of this machine's shards takes what its server has; another machine's carries its own over
        if (c) ok = prepare_client(c, game, s->shards ? NULL : migrate, user, &cm[i]);
    }
    if (!ok) {
        for (uint32_t i = 0; sm && i < servers; i++) discard_server_migration(game, &sm[i]);
        for (uint32_t i = 0; cm && i < clients; i++) {
            purr_client *c = purr_shard_client_session(s->shard_client, i);
            if (c) discard_client_migration(c, game, &cm[i]);
        }
        free(sm);
        free(cm);
        return false;
    }
    for (uint32_t i = 0; i < servers; i++) {
        purr_server *server = purr_shards_server(s->shards, i);
        if (server) commit_server(server, game, &sm[i]);
    }
    for (uint32_t i = 0; i < clients; i++) {
        purr_client *c = purr_shard_client_session(s->shard_client, i);
        if (!c) continue;
        commit_client(c, game, &cm[i]);
        purr_server *server = s->shards ? purr_shards_server(s->shards, i) : NULL;
        if (server && c->loaded) take_server_world(c, server);
    }
    free(sm);
    free(cm);
    if (s->shards) purr_shards_rebuilt(s->shards, game, true);
    if (s->shard_client) purr_shard_client_rebuilt(s->shard_client, game);
    if (s->stale && s->desc.game->hash != game->hash) clear_commands(&s->stale->commands);
    s->desc.game = game;
    purr_event_log_clear(&s->heard);
    return true;
}

bool purr_session_migrate(purr_session *s, const purr_game *game, const purr_migrate_fn migrate, void *user)
{
    const bool room = purr_session_hostless(s);
    if (room && !consensus_takes(s->client, game)) return false;
    if (!room && s->client && s->client->consensus) tear_down(s); // As in purr_session_set_game
    settle(s);
    if (s->server) {
        discard_preparation(s->server);
    }
    if (s->client) {
        purr_preparation_free(s->client->preparation);
        s->client->preparation = NULL;
        purr_event_log_clear(&s->client->preparation_events);
    }
    drop_over(s); // Laid out as the old build has it
    if (s->shards || s->shard_client) return migrate_shards(s, game, migrate, user);
    const bool own = s->server && s->client; // This machine's player, on its own server
    server_migration sm = {0};
    client_migration cm = {0};
    if (s->server && !prepare_server(s->server, game, migrate, user, &sm)) {
        discard_server_migration(game, &sm);
        return false;
    }
    if (s->client && !prepare_client(s->client, game, own ? NULL : migrate, user, &cm)) {
        discard_server_migration(game, &sm);
        discard_client_migration(s->client, game, &cm);
        return false;
    }
    // One no other machine was asked about has to leave the world as they have it
    if (room && !s->client->consensus->agreed
        && hash_of(game, cm.worlds[s->client->verified % s->client->ring], s->desc.jobs)
               != hash_of(s->client->game, world_at(s->client, s->client->verified), s->desc.jobs)) {
        discard_client_migration(s->client, game, &cm);
        return false;
    }
    consensus_world_free(s->desc.game, &s->kept); // As in purr_session_set_game
    if (s->server) commit_server(s->server, game, &sm);
    if (s->client) commit_client(s->client, game, &cm);
    if (own && s->client->loaded) take_server_world(s->client, s->server);
    if (s->stale && s->desc.game->hash != game->hash) clear_commands(&s->stale->commands);
    s->desc.game = game;
    record_server(s); // Its world is another layout's from here on
    return true;
}

uint32_t purr_session_remote_players(const purr_session *s)
{
    const purr_server *server = s ? s->server : NULL;
    uint32_t count = 0;
    if (s && s->shards && s->client) { // A sharded match here: everyone joins at its root, this machine's player too
        const purr_server *shard_root = purr_shards_server(s->shards, 0);
        const uint32_t own = (uint32_t)s->client->player;
        for (uint32_t p = 0; shard_root && p < shard_root->players; p++) {
            if (shard_root->connections[p].used && p != own) count++;
        }
        return count;
    }
    for (uint32_t p = 0; server && p < server->players; p++) {
        if (server->connections[p].used && !server->connections[p].local) count++;
    }
    return count;
}

bool purr_session_rewind(purr_session *s, const void *world)
{
    return purr_session_edit(s, world, NULL, NULL);
}

bool purr_session_edit(purr_session *s, const void *world, const purr_session_edit_fn edit, void *user)
{
    purr_server *server = s ? s->server : NULL;
    if (server) settle(s);
    if (!server || !s->client || !s->client->loaded || s->shards || s->shard_client || !world) return false;
    const purr_game *g = server->game;
    discard_preparation(server);
    purr_preparation_free(s->client->preparation);
    s->client->preparation = NULL;
    purr_event_log_clear(&server->preparation_events);
    purr_event_log_clear(&s->client->preparation_events);
    // Which commands are in it stays the match's as it is: those of the ticks let go are gone with them, and those
    // on their way, numbered on from them, go in as they would have
    void *kept = NULL;
    if (g->command && g->keep_commands) {
        kept = calloc(1, g->world_size);
        if (!kept) return false;
        g->copy_world(kept, server->world);
    }
    // A checkpoint starts a fresh session with an older game clock. Only the difference within this
    // session counts, and only the recorder changes numbering. Commands and inputs keep their ticks.
    if (g->world_tick) {
        const uint32_t removed = (uint32_t)g->world_tick(server->world) - (uint32_t)g->world_tick(world);
        if (removed <= server->tick - server->history_cut) server->history_cut += removed;
    }
    g->copy_world(server->world, world);
    forget_last_inputs(server);
    forget_events(server);
    for (uint32_t p = 0; p < server->players; p++) {
        if (server->connections[p].used) server->connections[p].view_start = server->tick;
    }
    // What loads and listings of the ticks let go found isn't the rewound world's to take: it asks again as it gets
    // there. (One the rewound world asked before, whose answer was still on its way, is dropped with them.) Those
    // still being carried out are dropped as they come; what their ticks saved and deleted is done all the same.
    (void)purr_server_drop_injected(server, PURR_STORED_MESSAGE);
    purr_storage_forget(&server->stored);
    purr_storage_clear(&server->storage);
    // ...but a match task the rewound world has waiting for one is asked for again, with the next tick's: its request
    // is in its frame, and it would wait for ever
    if (g->stored_again) {
        purr_engine_of(g)->storage_bind(server->world, &server->storage);
        g->stored_again(server->world);
        purr_engine_of(g)->storage_unbind(server->world);
    }
    if (kept) {
        g->keep_commands(server->world, kept);
        free_world(g, kept);
        free(kept);
    }
    purr_event_log sent = {0};
    if (edit) { // What its handlers ask of the match's store is the next tick's to carry out, as a start's is
        if (g->stored) purr_engine_of(g)->storage_bind(server->world, &server->storage);
        edit(user, server->world, &sent);
        if (g->stored) purr_engine_of(g)->storage_unbind(server->world);
    }
    server->ended = g->ended && g->ended(server->world);
    // Send the jump before any frame from it. Existing transfers may still own the old pack of this tick.
    server->pack = NULL;
    for (uint32_t p = 0; p < server->players; p++) {
        connection *c = &server->connections[p];
        if (!c->used || !c->greeted || mirrors(server, c)) continue;
        start_snapshot(server, c);
        c->sending_rewind = c->sending;
        c->sending_edit = c->sending && edit;
    }
    if (s->desc.correct_views) s->desc.correct_views(s->desc.user, &(purr_view_correction){.reset = true});
    discard_view_correction(s->client);
    take_server_world(s->client, server);
    const purr_event_log *out = s->client->desc.events;
    if (out && out->taken) hand_over(s->client, &sent, server->tick, PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED);
    else purr_event_log_free(&sent);
    return true;
}

void purr_session_record(purr_session *s, const purr_session_recorder *recorder)
{
    settle(s);
    s->recorder = recorder ? *recorder : (purr_session_recorder){0};
    s->following = s->journaling = false; // A match followed or journaled is told to this one from its latest tick
    record_server(s);
}
