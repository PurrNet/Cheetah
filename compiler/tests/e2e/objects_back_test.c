#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/debug.h"

static int said;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    if (kind != PURR_DEBUG_ERROR) return;
    said++;
    PURR_CHECK(strstr(text, "that the match no longer has. Keep a copy instead.") && strstr(text, "view 'S"));
    PURR_CHECK(strstr(text, " kept a Unit ") && file && strstr(file, "objects_back.purr") && line > 0);
}

static purr_local local;
static purr_views views;

static void frame(const purr_world *w, const purr_world *verified)
{
    purr_frame(w, NULL, 1, verified, NULL, 1, &local, &views);
}

static void tick(purr_world *w, const bool kill, const bool more)
{
    purr_event_log events = {0};
    purr_world_set_server_input(w, (Cmd){.kill = kill, .more = more});
    purr_world_tick_events(w, NULL, &events);
    purr_local_events(&local, &events);
    purr_event_log_free(&events);
}

static void makes(purr_world *w, const int hp)
{
    purr_world_set_server_input(w, (Cmd){.makes = hp});
    purr_world_tick(w);
}

// What the last frame left: the boss with `hp`, or none of it (0), beside the other one it keeps. The map has both
// throughout, and `twins` is whether what it was given last is the same
static void check(const int hp, const bool twins)
{
    const Ui *ui = &local.Ui;
    PURR_CHECK(ui->hp == hp && ui->heardHp == 1);
    PURR_CHECK(ui->groupHp == hp * 1000 + 1);
    PURR_CHECK(ui->score == 42 && ui->walked == 49000 + hp + 1);
    PURR_CHECK(ui->same == (hp > 0) && ui->twins == twins);
}

// The state as it's packed for a new build of the game, and read back
static void packed(void)
{
    static purr_local again;
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size), *twice = malloc(size);
    PURR_REQUIRE(bytes && twice);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
    PURR_CHECK(purr_local_pack(&again, twice, size) == size && memcmp(bytes, twice, size) == 0);
    free(bytes);
    free(twice);
    purr_local_free(&local);
    local = again;
    memset(&again, 0, sizeof again);
}

// `pack`: what the machine keeps goes through bytes after each frame
static void play(const bool pack)
{
    static purr_world w, none, one, sure;
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    purr_world_copy(&none, &w);
    tick(&w, false, false);
    purr_world_copy(&one, &w);
    frame(&w, &one);
    check(100, true);
    PURR_CHECK(local.Ui.sureHp == 100);
    if (pack) packed();

    // Guessed that it dies, twice over, and it doesn't: another object may have its place by then
    for (int more = 0; more < 2; more++) {
        purr_world_copy(&w, &one);
        for (int t = 2; t < 6; t++) {
            tick(&w, t == 2, more && t > 2);
            frame(&w, &one);
            check(0, true);
            PURR_CHECK(local.Ui.sureHp == 100); // The confirmed world has it all the while
            if (pack) packed();
        }
        purr_world_copy(&w, &one);
        for (int t = 2; t < 5; t++) {
            tick(&w, false, more);
            frame(&w, &one);
            check(100 - (t - 1) * 10, true);
            if (pack) packed();
        }
    }
    PURR_CHECK(said == (pack ? 2 : 1)); // Once for each code that reads it, however often it goes

    // Before it was made, and made again
    frame(&none, &none);
    PURR_CHECK(local.Ui.hp == 0 && local.Ui.heardHp == 0 && local.Ui.sureHp == 0 && local.Ui.walked == 49000 && !local.Ui.same);
    PURR_CHECK(said == 2);
    if (pack) packed();
    purr_world_copy(&w, &none);
    tick(&w, false, false);
    frame(&w, &w);
    check(100, true);
    PURR_CHECK(local.Ui.sureHp == 100);

    // The confirmed one goes and is back by itself
    purr_world_copy(&sure, &w);
    tick(&sure, true, false);
    frame(&w, &sure);
    check(100, true);
    PURR_CHECK(local.Ui.sureHp == 0);
    if (pack) packed();
    frame(&w, &w);
    PURR_CHECK(local.Ui.sureHp == 100);

    // It's gone as a match ends. The next one's first object is as this one's was, and another
    frame(NULL, NULL);
    if (pack) packed();
    frame(&w, &w);
    PURR_CHECK(local.Ui.hp == 0 && local.Ui.heardHp == 0 && local.Ui.sureHp == 0 && local.Ui.groupHp == 0 && !local.Ui.same);
    PURR_CHECK(!local.Ui.twins && local.Ui.score == 42 && local.Ui.walked == 49000);
    PURR_CHECK(said == 2);

    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&none);
    purr_world_free(&one);
    purr_world_free(&sure);
}

// One that's made in a tick that was guessed wrong is the one the same line makes as it's played again, with what that gives
// it, as an entity is
PURR_TEST(objects_back_made)
{
    static purr_world w, was;
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    tick(&w, false, false);
    for (int guessed = 1; guessed < 5; guessed++) {
        for (int made = 1; made < 5; made++) {
            purr_world_copy(&was, &w);
            makes(&w, guessed);
            frame(&w, &was);
            PURR_CHECK(local.Ui.liveHp == guessed && local.Ui.liveSame);
            purr_world_copy(&w, &was);
            makes(&w, made);
            frame(&w, &was);
            const bool same = guessed == made || (guessed > 2 && made > 2); // (Another line makes another one)
            PURR_CHECK(local.Ui.liveHp == (same ? made : 0) && local.Ui.liveSame == same);
            purr_world_copy(&w, &was);
            purr_local_free(&local);
            purr_local_init(&local);
        }
    }
    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&was);
}

// The other's comes late, and it's made first where the tick is played again: what's kept is still what was asked for
PURR_TEST(objects_back_asked)
{
    static purr_world w, was;
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    tick(&w, false, false);
    for (int i = 0; i < 4; i++) {
        purr_world_copy(&was, &w);
        purr_world_set_server_input(&w, (Cmd){.first = i & 1, .second = true, .spawns = i & 2});
        purr_world_tick(&w);
        frame(&w, &was);
        PURR_CHECK(local.Ui.asked == 1002 && local.Ui.askedSame);
        purr_world_copy(&w, &was);
        purr_world_set_server_input(&w, (Cmd){.first = !(i & 1), .second = true, .spawns = !(i & 2)});
        purr_world_tick(&w);
        frame(&w, &was);
        PURR_CHECK(local.Ui.asked == 1002 && local.Ui.askedSame);
        purr_world_copy(&w, &was);
        purr_local_free(&local);
        purr_local_init(&local);
    }
    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&was);
}

// One line makes many in one tick, and a method called three times one each: they're different ones, and each is found again
// as the tick is played again, also where fewer are made then
PURR_TEST(objects_back_many)
{
    static purr_world w, was;
    purr_local_init(&local);
    purr_world_init(&w, 1.0f);
    tick(&w, false, false);
    for (int made = 2; made < 5; made++) {
        purr_world_copy(&was, &w);
        purr_world_set_server_input(&w, (Cmd){.many = 3});
        purr_world_tick(&w);
        frame(&w, &was);
        PURR_CHECK(local.Ui.rowHp == 123567 && local.Ui.rowSame == 111111 && local.Ui.rowTwice == 0);
        purr_world_copy(&w, &was);
        purr_world_set_server_input(&w, (Cmd){.many = made});
        purr_world_tick(&w);
        frame(&w, &was);
        PURR_CHECK(local.Ui.rowHp == (made < 3 ? 120567 : 123567) && local.Ui.rowTwice == 0);
        PURR_CHECK(local.Ui.rowSame == (made == 3 ? 111111 : 111)); // (From the last one back)
        purr_world_copy(&w, &was);
        purr_local_free(&local);
        purr_local_init(&local);
    }
    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&was);
}

// One line makes one a tick: what's kept is the one of its own tick, also where the ticks are played again and it has
// another number, as another line made one before
PURR_TEST(objects_back_a_tick)
{
    static purr_world w, was;
    for (int keep = 2; keep < 7; keep++) {
        purr_local_init(&local);
        purr_world_init(&w, 1.0f);
        tick(&w, false, false);
        purr_world_copy(&was, &w);
        local.Ui.keepIn = keep;
        for (int again = 0; again < 2; again++) {
            purr_world_copy(&w, &was);
            for (int t = 2; t < 8; t++) {
                purr_world_set_server_input(&w, (Cmd){.more = true, .many = again && t == 2 ? 3 : 0});
                purr_world_tick(&w);
                frame(&w, &was);
                PURR_CHECK(local.Ui.moreHp == (t < keep ? 0 : keep) && local.Ui.moreTwins == (t >= keep));
            }
        }
        purr_local_free(&local);
        purr_world_free(&w);
        purr_world_free(&was);
    }
}

PURR_TEST(objects_back)
{
    purr_debug_log_to(hear);
    play(false);
    purr_debug_log_to(NULL);
}

PURR_TEST(objects_back_packed)
{
    purr_debug_log_to(hear);
    play(true);
    purr_debug_log_to(NULL);
}
