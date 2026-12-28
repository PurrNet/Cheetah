// A game whose input is longer than the supplied network's datagrams have room for (purr/net.h's purr_input_room),
// through the embed (purr/embed.h) with no Unity: platform/tests/embed_input.purr, whose input packs to 846 bytes.
// A player's input goes whole in one datagram, so on a network of 800 bytes a datagram the match would go on with
// every player's input doing nothing: the embed opens and joins no match on it, and says the numbers and what to
// change where the other program shows what Purr says (Unity's Console). On a network of 1,023 the same game plays.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/net.h"
#include "purr/platform.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr_test.h"

static struct {
    purr_embed *e;
    purr_embed_input input;
    purr_embed_network state; // As the last frame left it
    double now;
} bench;

static char program[] = "embed";

// One frame of a 60th of a second, as the other program runs one: nothing comes in (the test connects no one), and
// what the match wrote is taken and dropped
static void step(void)
{
    bench.now += 1.0 / 60.0;
    purr_embed_frame(bench.e, 1.0f / 60.0f, &bench.input, 800.0f, 600.0f);
    uint32_t size = 0;
    (void)purr_embed_network_out(bench.e, &size);
    purr_embed_network_of(bench.e, &bench.state);
}

static void run(const double seconds)
{
    for (const double until = bench.now + seconds; bench.now < until;) step();
}

static purr_embed_status status(void)
{
    purr_embed_status s;
    purr_embed_status_of(bench.e, &s);
    return s;
}

// What the game and its host said so far, as the other program reads it (purr_embed_log_next): a line each, the game's
// with "game: " before it and the host's problems with "problem: "
static char heard[1u << 16];
static size_t heard_size;

static bool said(const char *part)
{
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) {
        const char *kind = line.kind == PURR_EMBED_LOG_GAME ? "game: " : "problem: ";
        const int n = snprintf(heard + heard_size, sizeof heard - heard_size, "%s%s\n", kind, line.text);
        if (n > 0 && (size_t)n < sizeof heard - heard_size) heard_size += (size_t)n;
        else heard[heard_size] = '\0';
    }
    return strstr(heard, part) != NULL;
}

static void said_nothing_yet(void)
{
    (void)said("");
    heard_size = 0;
    heard[0] = '\0';
}

PURR_TEST(embed_input_a_supplied_network_with_no_room_for_the_games_input_carries_no_match)
{
    // What the test's numbers are of: the game's input as purrc packed it, and the room each network has
    PURR_REQUIRE(purr_game_api.max_input_bytes == 846u);
    PURR_REQUIRE(purr_input_room(800u) == 629u && purr_input_room(1023u) == 852u);

    char network[] = "--network", least[] = "800";
    char *argv[] = {program, network, least, (char *)"--start"};
    memset(&bench, 0, sizeof bench);
    bench.e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 4, .argv = argv});
    PURR_REQUIRE(bench.e != NULL);
    purr_embed_network_of(bench.e, &bench.state);
    said_nothing_yet();
    run(0.1);
    PURR_CHECK(bench.state.supplied && bench.state.datagram == 800u);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED); // Its own match, alone: an input goes on no network there

    // Opened: nothing is asked of the program, the match goes on closed, and the words are where the program shows them
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9000u));
    PURR_CHECK(strstr(purr_embed_refused(bench.e), "Session.Open: the game's own network couldn't open the match") != NULL);
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE && !status().open);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(said("problem: purr: this game's input can be up to 846 bytes, but this network's datagrams of 800 bytes "
                    "have room for only 629. Make the input smaller, or use a network with datagrams of at least 1017 "
                    "bytes (this program's transport sets the datagram size)\n"));

    // Joined: nothing is asked either, and the game hears that the join failed
    said_nothing_yet();
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "anywhere", 0u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    PURR_CHECK(status().state == PURR_SESSION_OFFLINE && status().reason == PURR_DISCONNECT_FAILED);
    PURR_CHECK(said("game: gone Failed: "));
    PURR_CHECK(said("problem: purr: this game's input can be up to 846 bytes, but this network's datagrams of 800 bytes "
                    "have room for only 629"));

    // A network that carries 1,016 bytes is a byte short still, and one of 1,017 has the room, as the words said
    said_nothing_yet();
    purr_embed_network_supply(bench.e, true, 1016u);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(!purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9000u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_IDLE && !status().open);
    PURR_CHECK(said("this network's datagrams of 1016 bytes have room for only 845"));
    said_nothing_yet();
    purr_embed_network_supply(bench.e, true, 1017u);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9000u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.datagram == 1017u && status().open);
    PURR_CHECK(!said("problem: "));

    // ...and PurrNet's UDP, of 1,023: the match opens on it, and one is joined on it
    purr_embed_network_supply(bench.e, true, 1023u);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 9001u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.datagram == 1023u && status().open);
    PURR_CHECK(status().state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "somewhere", 0u));
    run(0.1);
    PURR_CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && status().state == PURR_SESSION_CONNECTING);
    PURR_CHECK(!said("problem: "));
    purr_embed_destroy(bench.e);
    memset(&bench, 0, sizeof bench);
}
