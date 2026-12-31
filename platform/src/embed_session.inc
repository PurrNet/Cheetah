// What became of this machine's session, for code of the other program's that no match reaches: a menu that waits for a
// join, a lobby that lists who is there (purr/embed.h, purr_embed_session_next). Told by looking at the session as it's
// asked, so a program that never asks has none of it worked out. The players are the confirmed world's: one a
// prediction adds or takes away is never told.

#define ASKS_MOST 8u          // Joins, connects and opens on their way at once: past that the first is over
#define OPEN_WAIT_SECONDS 20.0 // An open match that has no room by then: the one who asked is told, and the match goes on
#define PORT_WAIT_SECONDS 5.0  // ...and one on a port that was said, which others find it by: it's open then without one

typedef struct session_ask {
    uint32_t number; // purr_embed_request's
    purr_session_request_kind kind;
    uint32_t gone;    // The disconnects counted before it: one past them is its own
    uint64_t match;   // The match this machine was in, or had been
    bool played;      // ...with a player of its own in it: one it ran with none is the match it joins (purr_session_play_here)
    uint32_t moves;   // purr_run_moves once it was taken: another since goes in its place
    bool port;        // An open that said its port, where others find the match with no room
    double since;     // An open: when the match was first seen open with no room (purr_run_heard_now). 0 till then
} session_ask;

static struct {
    bool in;            // It was told of the match this machine is in
    uint64_t match;     // ...which one, and whose Connected it was
    uint32_t connects;
    char room[PURR_NETWORK_ADDRESS_BYTES];
    uint32_t *players;  // ...and who is in it, by number, rising
    uint32_t player_count, player_room;
    uint32_t tick;      // ...as of this tick of the confirmed world's
    purr_embed_session_event *events; // To be told, from `next` on
    uint32_t event_count, event_room, next;
    session_ask asks[ASKS_MOST];
    uint32_t ask_count, asked;
} tells;

static purr_player_set tells_present; // The confirmed world's players, as they were last looked at

static void session_tells_end(void)
{
    free(tells.players);
    free(tells.events);
    memset(&tells, 0, sizeof tells);
}

static purr_embed_session_event *tell(const purr_embed_session_kind kind, const uint32_t number, const char *text)
{
    static purr_embed_session_event none;
    if (tells.next == tells.event_count) tells.next = tells.event_count = 0u;
    if (tells.event_count == tells.event_room) {
        const uint32_t room = tells.event_room ? tells.event_room * 2u : 8u;
        purr_embed_session_event *events = realloc(tells.events, room * sizeof *events);
        if (!events) return &none;
        tells.events = events;
        tells.event_room = room;
    }
    purr_embed_session_event *event = &tells.events[tells.event_count++];
    *event = (purr_embed_session_event){.kind = (uint32_t)kind, .number = number};
    snprintf(event->text, sizeof event->text, "%s", text ? text : "");
    return event;
}

// The ask at `i` is over: how it went
static void ask_over(const uint32_t i, const bool ok, const purr_disconnect_reason reason, const char *text)
{
    purr_embed_session_event *event = tell(PURR_EMBED_SESSION_ASKED, (uint32_t)reason, text);
    event->request = tells.asks[i].number;
    event->ok = ok;
    if (ok) snprintf(event->room, sizeof event->room, "%s", tells.room);
    memmove(&tells.asks[i], &tells.asks[i + 1u], (--tells.ask_count - i) * sizeof *tells.asks);
}

static const char ask_replaced[] = "Another call took its place.";

static bool player_told(const uint32_t player)
{
    for (uint32_t i = 0; i < tells.player_count; i++) if (tells.players[i] == player) return true;
    return false;
}

// Tells of each player who came and went up to the tick `until` of the confirmed world, in order: a frame can have many
// ticks, and the world it ends with has nobody who came and left within it, nor that a place has somebody else
static void tell_changes(const uint32_t until)
{
    if (!purr_run_game->embed || !purr_run_game->embed->players) return;
    purr_player_change change;
    for (uint32_t i = 0; purr_session_player_change(purr_run_session, i, &change); i++) {
        const uint32_t player = change.player.id;
        if (change.tick <= tells.tick || change.tick > until || player_told(player) == change.joined) continue;
        uint32_t at = 0;
        while (at < tells.player_count && tells.players[at] < player) at++;
        if (change.joined) {
            if (tells.player_count == tells.player_room) {
                const uint32_t room = tells.player_room ? tells.player_room * 2u : 8u;
                uint32_t *players = realloc(tells.players, room * sizeof *players);
                if (!players) return;
                tells.players = players;
                tells.player_room = room;
            }
            memmove(&tells.players[at + 1u], &tells.players[at], (tells.player_count++ - at) * sizeof *tells.players);
            tells.players[at] = player;
        } else {
            memmove(&tells.players[at], &tells.players[at + 1u], (--tells.player_count - at) * sizeof *tells.players);
        }
        tell(change.joined ? PURR_EMBED_SESSION_JOINED : PURR_EMBED_SESSION_LEFT, player, NULL);
    }
}

// Reads who is in the match by its confirmed world, and which tick's that is. False where there's no such world yet
static bool look_at_players(uint32_t *tick)
{
    const purr_embed_game *embed = purr_run_game->embed;
    const purr_view_worlds view = purr_session_view(purr_run_session);
    const void *world = view.verified;
    *tick = view.verified_tick;
    memset(tells_present.bits, 0, tells_present.words * sizeof *tells_present.bits);
    tells_present.words = 0u;
    if (!world) return false;
    if (embed && embed->players) embed->players(world, &tells_present);
    return true;
}

// Has `tells.players` be the set's, telling of each that came and went where `telling`
static void take_players(const bool telling)
{
    uint32_t count = 0;
    for (uint32_t w = 0; w < tells_present.words; w++) count += (uint32_t)__builtin_popcountll(tells_present.bits[w]);
    if (telling) {
        bool same = count == tells.player_count;
        for (uint32_t i = 0; same && i < count; i++) same = purr_players_has(&tells_present, tells.players[i] - 1u);
        if (same) return;
        for (uint32_t i = 0; i < tells.player_count; i++) {
            if (!purr_players_has(&tells_present, tells.players[i] - 1u)) tell(PURR_EMBED_SESSION_LEFT, tells.players[i], NULL);
        }
    }
    if (count > tells.player_room) {
        uint32_t *players = realloc(tells.players, count * sizeof *players);
        if (!players) return;
        tells.players = players;
        tells.player_room = count;
    }
    if (telling) {
        for (uint32_t w = 0; w < tells_present.words; w++) {
            for (uint64_t bits = tells_present.bits[w]; bits; bits &= bits - 1u) {
                const uint32_t player = w * 64u + (uint32_t)__builtin_ctzll(bits) + 1u;
                if (!player_told(player)) tell(PURR_EMBED_SESSION_JOINED, player, NULL);
            }
        }
    }
    tells.player_count = 0u;
    for (uint32_t w = 0; w < tells_present.words; w++) {
        for (uint64_t bits = tells_present.bits[w]; bits; bits &= bits - 1u) {
            tells.players[tells.player_count++] = w * 64u + (uint32_t)__builtin_ctzll(bits) + 1u;
        }
    }
}

static void look_at_session(void)
{
    // The match this machine is in: the one that was told, another, or none. One that changes hands meanwhile is the same
    const purr_session_status s = purr_session_status_of(purr_run_session);
    const uint64_t match = purr_session_generation(purr_run_session);
    const bool connected = s.client.state == PURR_SESSION_CONNECTED, moving = purr_session_changing_hands(purr_run_session);
    const bool stays = tells.in && (connected || moving) && tells.connects == purr_run_connects;

    // The matches that ended. An ask whose own one is: that was its join, or the room it couldn't open
    purr_disconnect_reason why;
    for (const char *message; (message = purr_session_next_gone(purr_run_session, &purr_run_gone_heard, &why)) != NULL;) {
        tell(PURR_EMBED_SESSION_DISCONNECTED, (uint32_t)why, message)->ok = stays;
        for (uint32_t i = 0; i < tells.ask_count;) {
            if ((int32_t)(purr_run_gone_heard - tells.asks[i].gone) > 0) ask_over(i, false, why, message);
            else i++;
        }
    }

    if (!stays) {
        tells.in = false;
        tells.player_count = 0u;
    }
    uint32_t tick;
    if (connected && !tells.in && look_at_players(&tick)) {
        // Once its own player is in it, so who is there is whole from the first
        const int32_t own = purr_player_index(s.client.player);
        const bool counts = purr_run_game->embed && purr_run_game->embed->players;
        if (own < 0 || !counts || purr_players_has(&tells_present, (uint32_t)own)) {
            tells.in = true;
            tells.match = match;
            tells.connects = purr_run_connects;
            tells.tick = tick;
            take_players(false);
            tell(PURR_EMBED_SESSION_CONNECTED, s.client.player.id, NULL);
        }
    }
    const char *room = tells.in ? purr_run_room : "";
    if (strcmp(room, tells.room) != 0 && !(tells.in && moving)) { // (One that changes hands has the room it had till it has)
        snprintf(tells.room, sizeof tells.room, "%s", room);
        tell(PURR_EMBED_SESSION_ROOM, 0u, tells.room);
    }
    if (tells.in && connected) {
        if (tells.match != match) {
            tells.match = match;
            tell(PURR_EMBED_SESSION_HOST, s.server, NULL);
        }
        if (look_at_players(&tick)) {
            if (tick > tells.tick) { // (Never back: what it showed before was told)
                tell_changes(tick);
                tells.tick = tick;
            }
            take_players(true); // What came as a whole world, with no word of who came and went
        }
    }

    for (uint32_t i = 0; i < tells.ask_count;) {
        session_ask *ask = &tells.asks[i];
        if (ask->moves != purr_run_moves) {
            ask_over(i, false, PURR_DISCONNECT_LEFT, ask_replaced);
        } else if (!tells.in || !connected) {
            i++;
        } else if (ask->kind != PURR_REQUEST_OPEN) {
            if (match != ask->match || (!ask->played && s.client.player.id)) ask_over(i, true, PURR_DISCONNECT_LEFT, NULL);
            else i++;
        } else if (tells.room[0]) {
            char text[PURR_MESSAGE_BYTES] = "";
            if (ask->port && purr_run_port_missed) port_missed(text, tells.room, "");
            ask_over(i, true, PURR_DISCONNECT_LEFT, text);
        } else if (s.server && s.open) {
            if (ask->since == 0.0) ask->since = purr_run_heard_now > 0.0 ? purr_run_heard_now : 1e-9;
            const double waited = purr_run_heard_now - ask->since;
            const bool there = ask->port && purr_run_on_port(); // On its port, which is what was asked for
            const char *none = purr_platform_room_why();
            if (!none[0] && there) none = purr_platform_room_unreached();
            if (!none[0] && there && waited > PORT_WAIT_SECONDS)
                none = "No room code yet. Check the internet connection. Players can join by this computer's address.";
            if (!none[0] && waited > OPEN_WAIT_SECONDS) none = "No room code came in 20 seconds. Check the internet connection.";
            char text[PURR_MESSAGE_BYTES] = "";
            if (ask->port && purr_run_port_missed) port_missed(text, "", none);
            if (none[0]) ask_over(i, there, there ? PURR_DISCONNECT_LEFT : PURR_DISCONNECT_FAILED, text[0] ? text : none);
            else i++;
        } else i++;
    }
}

// Before a request is done: what came before it is told first, and it's counted from here
static session_ask ask_begin(const purr_session_request *request)
{
    look_at_session();
    const purr_session_status s = purr_session_status_of(purr_run_session);
    return (session_ask){
        .kind = request->kind,
        .gone = s.disconnects,
        .played = s.client.player.id != 0u,
        .match = purr_session_generation(purr_run_session),
        .port = request->port != PURR_PORT_UNSAID,
    };
}

// ...and once it was taken: its number, which its end is told by where it's one that has an end
static uint32_t ask_taken(session_ask ask)
{
    if (!++tells.asked) tells.asked = 1u;
    ask.number = tells.asked;
    ask.moves = purr_run_moves;
    // Those before it that it goes in the place of: a match started, joined or left, and a room called off
    for (uint32_t i = 0; i < tells.ask_count;) {
        const bool off = ask.kind == PURR_REQUEST_CLOSE && tells.asks[i].kind == PURR_REQUEST_OPEN;
        if (off || tells.asks[i].moves != purr_run_moves) ask_over(i, false, PURR_DISCONNECT_LEFT, ask_replaced);
        else i++;
    }
    if (ask.kind == PURR_REQUEST_JOIN || ask.kind == PURR_REQUEST_CONNECT || ask.kind == PURR_REQUEST_OPEN) {
        if (tells.ask_count == ASKS_MOST) ask_over(0u, false, PURR_DISCONNECT_LEFT, ask_replaced);
        tells.asks[tells.ask_count++] = ask;
    }
    return ask.number;
}

bool purr_embed_session_next(purr_embed *e, purr_embed_session_event *out)
{
    if (!here(e) || !purr_run_session || !purr_run_game) return false;
    if (tells.next == tells.event_count) look_at_session();
    if (tells.next == tells.event_count) return false;
    *out = tells.events[tells.next++];
    return true;
}

uint32_t purr_embed_player_at(const purr_embed *e, const uint32_t place)
{
    return here(e) && place < tells.player_count ? tells.players[place] : 0u;
}
