// Packets of the other program's own between players' machines (purr_embed_send_packet): the embed hosts a match on the
// loopback with two of the engine's own sessions in it, one of which hears what this file says it does.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/network.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr_test.h"

static purr_loopback *net;
static double now;
static purr_embed *e;
static purr_session *guests[2];

static bool host_on(void *self, purr_transport *out)
{
    (void)self;
    *out = purr_loopback_endpoint(net, 1);
    return true;
}

static bool join_on(void *self, const char *address, purr_transport *out, purr_address *server)
{
    (void)self, (void)address, (void)out, (void)server;
    return false;
}

static void address_of(void *self, char *out, const size_t size)
{
    (void)self;
    snprintf(out, size, "loopback");
}

static const purr_network network = {.host = host_on, .join = join_on, .address = address_of};

// What each guest heard, and what the embed did
typedef struct came {
    uint32_t count, sender, type, size;
    uint8_t data[PURR_PACKET_BYTES];
} came;

static came guest_came[2], embed_came;

static void on_guest(void *user, const purr_player_id sender, const uint32_t type, const uint8_t *data, const uint32_t size)
{
    came *of = user;
    *of = (came){.count = of->count + 1u, .sender = sender.id, .type = type, .size = size};
    memcpy(of->data, data, size);
}

static void run(const int frames)
{
    for (int i = 0; i < frames; i++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        for (int g = 0; g < 2; g++) if (guests[g]) purr_session_update(guests[g], now);
        uint32_t sender, type, size;
        for (const uint8_t *data; (data = purr_embed_packet_next(e, &sender, &type, &size)) != NULL;) {
            on_guest(&embed_came, (purr_player_id){sender}, type, data, size);
        }
    }
}

static void forget(void)
{
    memset(guest_came, 0, sizeof guest_came);
    memset(&embed_came, 0, sizeof embed_came);
}

static uint32_t player_of(const int guest)
{
    return purr_session_status_of(guests[guest]).client.player.id;
}

// The game's log, of which the test wants how often a part of it was said
static uint32_t said(const char *part)
{
    uint32_t times = 0;
    for (purr_embed_said line; purr_embed_log_next(NULL, &line);) times += strstr(line.text, part) != NULL;
    return times;
}

static void begin(const bool open)
{
    static char program[] = "embed", start[] = "--start";
    char *argv[] = {program, start};
    net = purr_loopback_create(3);
    now = 0.0;
    forget();
    purr_network_set(&network);
    e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    run(5);
    if (!open) return;
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_OPEN, NULL, 0));
    run(2);
    for (int g = 0; g < 2; g++) {
        guests[g] = purr_session_create(&(purr_session_desc){.game = &purr_game_api});
        purr_session_join(guests[g], purr_loopback_endpoint(net, (uint16_t)(g + 2)), purr_loopback_address(1), now);
        run(60);
        PURR_REQUIRE(purr_session_status_of(guests[g]).client.state == PURR_SESSION_CONNECTED);
    }
}

static void end(void)
{
    purr_embed_destroy(e);
    e = NULL;
    for (int g = 0; g < 2; g++) {
        if (guests[g]) purr_session_destroy(guests[g]);
        guests[g] = NULL;
    }
    purr_network_set(NULL);
    purr_loopback_destroy(net);
    (void)said("");
}

// A type is its name and its fields: the same number for the same two, on every machine and in every run
PURR_TEST(embed_packets_a_type_is_its_name_and_its_fields)
{
    begin(false);
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "sequence:u16,data:bytes");
    PURR_REQUIRE(voice != 0u);
    PURR_CHECK(purr_embed_packet_type(e, "Voice.VoiceFrame", "sequence:u16,data:bytes") == voice);
    PURR_CHECK(purr_embed_refused(e)[0] == '\0');
    const uint32_t others[] = {
        purr_embed_packet_type(e, "Voice.VoiceFrame", "sequence:u32,data:bytes"),
        purr_embed_packet_type(e, "Chat.VoiceFrame", "sequence:u16,data:bytes"),
        purr_embed_packet_type(e, "Voice.VoiceFrames", "equence:u16,data:bytes"),
        purr_embed_packet_type(e, "Voice.Ping", ""),
    };
    for (int i = 0; i < 4; i++) {
        PURR_CHECK(others[i] != 0u && others[i] != voice);
        for (int k = 0; k < i; k++) PURR_CHECK(others[i] != others[k]);
    }
    PURR_CHECK(purr_embed_packet_type(e, "", "a:i32") == 0u && purr_embed_refused(e)[0]);
    PURR_CHECK(purr_embed_packet_type(e, "A", NULL) == 0u && purr_embed_refused(e)[0]);
    // Past the most there are
    char name[32];
    uint32_t made = 5u;
    for (; made < 300u; made++) {
        snprintf(name, sizeof name, "Many.Of%u", (unsigned)made);
        if (!purr_embed_packet_type(e, name, "")) break;
    }
    PURR_CHECK(made == 256u && strstr(purr_embed_refused(e), "256") != NULL);
    PURR_CHECK(purr_embed_packet_type(e, "Voice.Ping", "") == others[3]); // One it has is no more of them
    end();
}

// To everyone, to some and to nobody, both ways, and only what each machine hears
PURR_TEST(embed_packets_go_to_those_who_hear_them)
{
    begin(true);
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "sequence:u16,data:bytes");
    const uint32_t ping = purr_embed_packet_type(e, "Voice.Ping", "");
    PURR_REQUIRE(voice && ping);
    for (int g = 0; g < 2; g++) PURR_REQUIRE(purr_session_hear_packets(guests[g], &voice, 1u, on_guest, &guest_came[g]));
    PURR_CHECK(purr_embed_hear_packets(e, &voice, 1u));
    run(10);

    PURR_CHECK(purr_embed_send_packet(e, voice, NULL, 0u, "hello", 5u));
    run(10);
    for (int g = 0; g < 2; g++) {
        PURR_CHECK(guest_came[g].count == 1u && guest_came[g].type == voice && guest_came[g].sender == purr_embed_player_at(e, 0u));
        PURR_CHECK(guest_came[g].size == 5u && memcmp(guest_came[g].data, "hello", 5u) == 0);
    }
    PURR_CHECK(embed_came.count == 0u); // Nobody hears their own

    forget();
    const uint32_t second = player_of(1);
    PURR_CHECK(purr_embed_send_packet(e, voice, &second, 1u, "you", 3u));
    PURR_CHECK(purr_embed_send_packet(e, voice, &second, 0u, "nobody", 6u)); // An empty list is nobody, not everyone
    PURR_CHECK(purr_embed_send_packet(e, ping, NULL, 0u, NULL, 0u));         // One nobody hears goes nowhere
    run(10);
    PURR_CHECK(guest_came[0].count == 0u && guest_came[1].count == 1u && guest_came[1].size == 3u);

    PURR_CHECK(purr_session_send_packet(guests[0], voice, NULL, 0u, (const uint8_t *)"back", 4u) == PURR_PACKET_SENT);
    PURR_CHECK(purr_session_send_packet(guests[0], ping, NULL, 0u, NULL, 0u) == PURR_PACKET_SENT);
    run(10);
    PURR_CHECK(embed_came.count == 1u && embed_came.sender == player_of(0) && embed_came.type == voice);
    PURR_CHECK(embed_came.size == 4u && memcmp(embed_came.data, "back", 4u) == 0);

    // Another type of it as well, one with nothing in it but that it came
    forget();
    const uint32_t both[] = {voice, ping};
    PURR_CHECK(purr_embed_hear_packets(e, both, 2u));
    PURR_CHECK(purr_session_send_packet(guests[1], ping, NULL, 0u, NULL, 0u) == PURR_PACKET_SENT);
    run(10);
    PURR_CHECK(embed_came.count == 1u && embed_came.type == ping && embed_came.size == 0u && embed_came.sender == second);

    // ...and none any more: also not one that came before it was said and waited
    forget();
    PURR_CHECK(purr_session_send_packet(guests[1], voice, NULL, 0u, (const uint8_t *)"late", 4u) == PURR_PACKET_SENT);
    now += 1.0 / 60.0;
    purr_loopback_set_time(net, now);
    purr_session_update(guests[1], now);
    purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    PURR_CHECK(purr_embed_hear_packets(e, NULL, 0u));
    run(10);
    PURR_CHECK(embed_came.count == 0u);
    end();
}

// What this machine hears goes on in the match after this one
PURR_TEST(embed_packets_are_heard_across_matches)
{
    begin(true);
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "data:bytes");
    PURR_CHECK(purr_embed_hear_packets(e, &voice, 1u));
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_LEAVE, NULL, 0u));
    run(30);
    PURR_CHECK(!purr_embed_send_packet(e, voice, NULL, 0u, "a", 1u));
    PURR_CHECK(strstr(purr_embed_refused(e), "this machine is in no match, so Voice.VoiceFrame wasn't sent. Send it after Session.Connected.") != NULL);
    PURR_CHECK(purr_embed_request(e, PURR_REQUEST_START, NULL, 0u));
    run(5);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_OPEN, NULL, 0u));
    run(5);
    purr_session_join(guests[0], purr_loopback_endpoint(net, 4), purr_loopback_address(1), now);
    run(60);
    PURR_REQUIRE(purr_session_status_of(guests[0]).client.state == PURR_SESSION_CONNECTED);
    forget();
    PURR_CHECK(purr_session_send_packet(guests[0], voice, NULL, 0u, (const uint8_t *)"again", 5u) == PURR_PACKET_SENT);
    run(10);
    PURR_CHECK(embed_came.count == 1u && embed_came.size == 5u);
    end();
}

// One that waited long for a program that didn't ask is dropped, as a voice of a page hidden till now would be heard late
PURR_TEST(embed_packets_that_waited_long_are_dropped)
{
    begin(true);
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "data:bytes");
    PURR_CHECK(purr_embed_hear_packets(e, &voice, 1u));
    run(10);
    for (int i = 0; i < 180; i++) { // Three seconds of frames nobody asks after, one said a second
        if (i % 60 == 30) PURR_CHECK(purr_session_send_packet(guests[0], voice, NULL, 0u, (const uint8_t *)"012" + i / 60, 1u) == PURR_PACKET_SENT);
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
        for (int g = 0; g < 2; g++) purr_session_update(guests[g], now);
    }
    run(1);
    PURR_CHECK(embed_came.count == 2u && embed_came.size == 1u && embed_came.data[0] == '2');
    end();
}

// Every send that can't go says why, each time to the caller and once in a while in the log
PURR_TEST(embed_packets_that_cant_go_say_why)
{
    begin(true);
    static const uint8_t bytes[PURR_PACKET_BYTES + 1u];
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "data:bytes");
    (void)said("");
    PURR_CHECK(purr_embed_send_packet(e, voice, NULL, 0u, bytes, PURR_PACKET_BYTES));
    PURR_CHECK(purr_embed_refused(e)[0] == '\0');
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(!purr_embed_send_packet(e, voice, NULL, 0u, bytes, PURR_PACKET_BYTES + 1u));
        PURR_CHECK(strcmp(purr_embed_refused(e), "Session.SendPacket: Voice.VoiceFrame takes 513 bytes and a packet holds 512, so it "
                                                 "wasn't sent. Make its lists or text shorter, or send it in parts.") == 0);
    }
    PURR_CHECK(said("takes 513 bytes") == 1u);
    run(60);
    int sent = 0;
    while (sent < 100 && purr_embed_send_packet(e, voice, NULL, 0u, bytes, 1u)) sent++;
    PURR_CHECK(sent == 15 && strstr(purr_embed_refused(e), "60 packets of one type a second") != NULL);
    PURR_CHECK(said("60 packets of one type a second") == 1u && said("bytes and a packet") == 0u);
    run(60 * 6);
    PURR_CHECK(!purr_embed_send_packet(e, voice, NULL, 0u, bytes, PURR_PACKET_BYTES + 1u));
    PURR_CHECK(said("takes 513 bytes") == 1u); // Said again, as it's still so
    // Many types at once
    char name[32];
    uint32_t all = 0;
    for (int i = 0; i < 10; i++) {
        snprintf(name, sizeof name, "Many.Of%d", i);
        const uint32_t type = purr_embed_packet_type(e, name, "");
        while (all < 200u && purr_embed_send_packet(e, type, NULL, 0u, NULL, 0u)) all++;
    }
    PURR_CHECK(all == 60u && strstr(purr_embed_refused(e), "240 packets of all types a second") != NULL);

    // What is no type of the game's, and more of them than a machine hears
    PURR_CHECK(!purr_embed_send_packet(e, voice + 1u, NULL, 0u, NULL, 0u) && purr_embed_refused(e)[0]);
    const uint32_t wrong = voice + 1u;
    PURR_CHECK(!purr_embed_hear_packets(e, &wrong, 1u) && purr_embed_refused(e)[0]);
    uint32_t types[PURR_PACKET_TYPES + 1u];
    for (uint32_t i = 0; i <= PURR_PACKET_TYPES; i++) {
        snprintf(name, sizeof name, "Heard.Of%u", (unsigned)i);
        types[i] = purr_embed_packet_type(e, name, "");
    }
    PURR_CHECK(purr_embed_hear_packets(e, types, PURR_PACKET_TYPES));
    PURR_CHECK(!purr_embed_hear_packets(e, types, PURR_PACKET_TYPES + 1u) && strstr(purr_embed_refused(e), "32 types") != NULL);
    end();
}

// While a frame runs on a thread beside the program's, a send doesn't wait for it: whether it may go is answered at once,
// and it goes as the frame is over
PURR_TEST(embed_packets_are_sent_while_a_frame_runs_beside)
{
    begin(true);
    static const uint8_t bytes[PURR_PACKET_BYTES + 1u];
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "data:bytes");
    for (int g = 0; g < 2; g++) PURR_REQUIRE(purr_session_hear_packets(guests[g], &voice, 1u, on_guest, &guest_came[g]));
    run(60);
    forget();
    (void)said("");
    now += 1.0 / 60.0;
    purr_loopback_set_time(net, now);
    PURR_REQUIRE(purr_embed_frame_begin(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f));
    const uint32_t second = player_of(1), odd[] = {second, 99u, 0u};
    PURR_CHECK(purr_embed_send_packet(e, voice, NULL, 0u, "all", 3u));
    PURR_CHECK(purr_embed_send_packet(e, voice, odd, 3u, "you!!", 5u));
    PURR_CHECK(purr_embed_send_packet(e, voice, odd, 0u, "nobody", 6u));
    PURR_CHECK(!purr_embed_send_packet(e, voice, NULL, 0u, bytes, PURR_PACKET_BYTES + 1u));
    int sent = 3;
    while (sent < 100 && purr_embed_send_packet(e, voice, &second, 1u, bytes, 1u)) sent++;
    PURR_CHECK(sent == 15); // The same burst as with no frame beside it, those before counted
    PURR_CHECK(purr_embed_frame_ready(e, true));
    PURR_CHECK(said("takes 513 bytes") == 1u);
    run(10);
    PURR_CHECK(guest_came[0].count == 1u && guest_came[0].size == 3u && memcmp(guest_came[0].data, "all", 3u) == 0);
    PURR_CHECK(guest_came[1].count == 14u);
    end();
}

// A machine that runs a match with nobody on it is no player of it: it sends none, and is told so
PURR_TEST(embed_packets_are_players_alone)
{
    static char program[] = "embed", start[] = "--start", host[] = "--host", none[] = "--no-player";
    char *argv[] = {program, start, host, none};
    net = purr_loopback_create(3);
    now = 0.0;
    purr_network_set(&network);
    e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 4, .argv = argv});
    PURR_REQUIRE(e != NULL);
    run(10);
    const uint32_t voice = purr_embed_packet_type(e, "Voice.VoiceFrame", "data:bytes");
    PURR_CHECK(!purr_embed_send_packet(e, voice, NULL, 0u, "a", 1u));
    PURR_CHECK(strstr(purr_embed_refused(e), "this machine runs the match with no player in it, and only players send packets") != NULL);
    end();
}
