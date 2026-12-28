#pragma once

#include "purr/session.h"

// One game build, many independent authoritative matches. Call from one host
// thread; ticks may use the shared jobs pool. No window, local player or views.
// The supplied transport is owned until destroy. Credentials require an
// encrypted, authenticated transport; plain UDP is for anonymous testing only.
#define PURR_HOSTING_CREDENTIAL_BYTES 512u
#define PURR_HOSTING_PARAMETER_BYTES 512u
#define PURR_HOSTING_IDENTITY_BYTES 32u

typedef struct purr_hosting purr_hosting;
typedef struct purr_hosting_client purr_hosting_client;

typedef enum purr_hosting_result {
    PURR_HOSTING_PENDING,
    PURR_HOSTING_ACCEPTED,
    PURR_HOSTING_DENIED,
    PURR_HOSTING_FULL,
    PURR_HOSTING_NOT_FOUND,
    PURR_HOSTING_TIMED_OUT,
    PURR_HOSTING_INVALID,
    PURR_HOSTING_WRONG_VERSION,
} purr_hosting_result;

typedef struct purr_hosting_request {
    uint64_t request; // Host-assigned handle, for asynchronous authorization.
    uint64_t match;   // 0 requests a new match; otherwise join this match.
    purr_address peer;
    const uint8_t *credential;
    uint32_t credential_size;
    const uint8_t *parameters; // Application-defined create parameters, copied.
    uint32_t parameter_size;
} purr_hosting_request;

typedef struct purr_hosting_grant {
    // Stable opaque identity supplied by the verifier, never by the client.
    // Zero means anonymous. Identity and credentials never enter world bytes.
    uint8_t identity[PURR_HOSTING_IDENTITY_BYTES];
} purr_hosting_grant;

typedef struct purr_hosting_desc {
    const purr_game *game;
    purr_transport transport;
    const purr_jobs *jobs;
    // Where its matches keep their store (Storage.Save and Load in match code:
    // purr_server_desc.io), unless a match's description names its own. Every
    // match shares it, so a game that hosts several worlds says which in its
    // keys. NULL: nowhere.
    const struct purr_io *io;
    uint32_t max_matches; // 0: 64; at most 4096.
    uint32_t max_connections; // 0: 256; at most PURR_PLAYERS_MOST (shared with matches).
    uint32_t tick_rate; // Ticks a second of a match whose description says none; 0: the game's
    uint32_t timeout;   // Seconds of silence before a player of such a match is dropped; 0: the game's
    double idle_seconds; // Empty matches expire after this; 0: 60 seconds.
    // Everyone who asks for a new match plays in the same one: the first of them has it made, and once it's over the next
    // does. A sharded world's players do so already (purr_hosting_front).
    bool one_match;
    bool allow_anonymous_create;
    bool allow_anonymous_join;
    uint64_t (*entropy)(void); // Required: IDs and admission attempts are not reused.
    void *user;
    // True only where the transport protects credentials, e.g. WebRTC/DTLS.
    bool (*secure_peer)(void *user, purr_address peer);
    // Called once per request, outside ticks. PENDING is completed with resolve.
    // With no verifier, the explicit anonymous policies above decide admission.
    purr_hosting_result (*authorize)(void *user, const purr_hosting_request *request,
                                    purr_hosting_grant *grant);
    // Who a peer is, where the transport finds out (purr/gate.h): asked of each request of this build's before
    // `authorize` or the anonymous policies, again as the request is repeated while it says _WAITING, and not of one
    // that joins a match only its server decides about (purr_hosting_open, but the front's). NULL: nobody asks.
    void *identity_user;
    purr_identity_fn identity;
    // Builds a normal server description for a newly authorized match. The
    // host supplies game/transports/jobs/entropy; select start/seed/rate here.
    // start must remain valid after return until immediate server creation;
    // use host-owned/static storage, not a callback-local stack value.
    bool (*start)(void *user, const purr_hosting_request *request, purr_server_desc *match);
    // Standard service lifecycle, outside ticks. ready runs once; poll can
    // complete external auth work or create/stop matches through the host API.
    void (*ready)(void *user, purr_hosting *host);
    void (*poll)(void *user, purr_hosting *host, double now);
    // Keeps what its matches are made of, to run them again (purr_replay): for
    // each match, `record_begin` as it starts, with its world before its first
    // tick, the ticks it has run and its ticks a second, which gives what the
    // host keeps of it (NULL: this match isn't recorded); `record_tick` after
    // each tick, with that and the tick's journal record
    // (purr_server_desc.journal: the bytes are the server's until the call
    // returns); `record_end` as the match stops, or its host does. On the
    // thread that updates the host. A match whose description has a journal
    // of its own (a sharded world's shards) isn't told. NULL `record_begin`:
    // nothing is recorded. A recording says nothing of who played: players are
    // their indexes in it.
    void *record_user;
    void *(*record_begin)(void *user, uint64_t match, const void *world, uint32_t tick, uint32_t tick_rate);
    void (*record_tick)(void *user, void *recording, uint32_t tick, const uint8_t *record, uint32_t size);
    void (*record_end)(void *user, void *recording);
} purr_hosting_desc;

purr_hosting *purr_hosting_create(const purr_hosting_desc *desc, double now);
void purr_hosting_destroy(purr_hosting *host);
void purr_hosting_update(purr_hosting *host, double now);
bool purr_hosting_resolve(purr_hosting *host, uint64_t request, purr_hosting_result result,
                          const purr_hosting_grant *grant);
// Trusted in-process entry points; never exposed as unauthenticated requests.
uint64_t purr_hosting_start(purr_hosting *host, const purr_server_desc *desc);
bool purr_hosting_stop(purr_hosting *host, uint64_t match);
// Enumerate active matches from a host callback. Advance *slot from zero until the returned ID is zero.
uint64_t purr_hosting_next_match(const purr_hosting *host, uint32_t *slot);
uint32_t purr_hosting_match_count(const purr_hosting *host);
const void *purr_hosting_world(const purr_hosting *host, uint64_t match);
// A sharded world's shards are matches the host keeps (purr/shards.h): the
// server of one, and keeping it running though no player is in it. The
// front match is the one a request for match 0 joins, instead of creating
// one: a sharded world's root, where its players join it (0: none).
purr_server *purr_hosting_server(purr_hosting *host, uint64_t match);
bool purr_hosting_keep(purr_hosting *host, uint64_t match);
void purr_hosting_front(purr_hosting *host, uint64_t match);
// Requests to join a match are accepted without a credential or authorize:
// its server takes only players it admitted (purr_server_admit), as a sharded
// world's regions do.
bool purr_hosting_open(purr_hosting *host, uint64_t match);
bool purr_hosting_player_identity(const purr_hosting *host, uint64_t match, purr_player_id player, uint8_t identity[32]);

typedef struct purr_hosting_client_desc {
    purr_transport transport;
    purr_address server;
    uint64_t match; // 0 creates; nonzero joins.
    uint64_t nonce; // Fresh nonzero unpredictable value per attempt.
    uint8_t simulation[32]; // Generated game's compatibility identity.
    const uint8_t *credential;
    uint32_t credential_size;
    const uint8_t *parameters;
    uint32_t parameter_size;
    bool secure; // The caller guarantees the transport's protection.
} purr_hosting_client_desc;

// Owns the supplied transport on success only. Requests retry idempotently.
purr_hosting_client *purr_hosting_client_create(const purr_hosting_client_desc *desc, double now);
// Another admission to the same server over `first`'s transport, to join
// `match` with no credential (a sharded world's other shards: see
// purr_hosting_open). Each datagram goes to the admission it's for, whichever
// is updated; the transport closes with the last of them.
purr_hosting_client *purr_hosting_client_beside(purr_hosting_client *first, uint64_t match, uint64_t nonce, double now);
// The admission a transport from purr_hosting_client_transport is of, or NULL.
purr_hosting_client *purr_hosting_client_of(purr_transport transport);
void purr_hosting_client_destroy(purr_hosting_client *client);
void purr_hosting_client_update(purr_hosting_client *client, double now);
purr_hosting_result purr_hosting_client_result(const purr_hosting_client *client);
uint64_t purr_hosting_client_match(const purr_hosting_client *client);
purr_address purr_hosting_client_address(const purr_hosting_client *client);
// Once accepted, this endpoint is handed to purr_client/purr_session. Closing
// it detaches the endpoint; destroy the hosting client after the session.
purr_transport purr_hosting_client_transport(purr_hosting_client *client);
