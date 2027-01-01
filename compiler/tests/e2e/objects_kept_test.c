#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "purr/debug.h"

static int said, gone, changed;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    if (kind != PURR_DEBUG_ERROR) return;
    said++;
    static const char *const code[] = {"view 'Show'", "view 'Later'", "view 'Sure'", "view 'Tell'", "view 'Marks'", "local handler 'OnHit'"};
    for (int i = 0; i < 6; i++) gone += strstr(text, "that the match no longer has. Keep a copy instead.") && strstr(text, code[i]);
    changed += strstr(text, "view 'Heal' changed a") && strstr(text, " of the match's. Do it in a system.");
    PURR_CHECK(file && strstr(file, "objects_kept.purr") && line > 0);
}

// What the row `id` has after tick `t`, where it was made as the match started: what's lost of one that's gone is all of it
static int hp_of(const int id, const int t)
{
    if (id == 2 && t >= 8) return 0;
    return id == 4 && t > 12 ? 48 : id * t;
}

typedef struct seen {
    int frames, own; // How many there were, and what this machine's own row has
    bool ours;       // What the last one left, for the handlers of the next
    bool lost;       // One heard of the row that went
} seen;

// What the frame of tick `t` leaves, worked out by hand: `sure` is the confirmed world's tick
static void check_frame(const purr_local *local, seen *was, const int t, const int sure)
{
    const Fx *fx = &local->Fx;
    const bool ours = was->ours;
    was->frames++;
    was->ours = was->frames % 2 == 0;
    PURR_CHECK(fx->frames == was->frames && fx->ours == was->ours);
    if (t >= 3 && was->ours) was->own += 5;
    PURR_CHECK(fx->any == (t >= 3));
    PURR_CHECK(fx->units == (was->frames - 1) * 2);
    PURR_CHECK(fx->heardHp == t);
    PURR_CHECK(fx->heardLater == (ours ? was->own : t));
    PURR_CHECK(fx->sureHp == (sure < 3 || sure >= 8 ? 0 : 2000 + sure * 2));
    if (t < 3) return;
    const int one = hp_of(1, t), two = hp_of(2, t), three = hp_of(3, t), four = hp_of(4, t);
    PURR_CHECK(fx->id == (t < 8 ? 2 : 0) && fx->hp == two && fx->logged == (t < 8 ? t : 0));
    const purr_str name = purr_text_view(fx->name);
    PURR_CHECK(t < 8 ? name.bytes == 5 && memcmp(name.ptr, "row 2", 5) == 0 : name.bytes == 0);
    PURR_CHECK(fx->seenHp == ((one * 100 + two) * 100 + three) * 100 + four);
    PURR_CHECK(fx->mapHp == two * 100 + three);
    PURR_CHECK(fx->entryHp == (four * 100 + two) * 100 + was->own - (was->ours ? 5 : 0)); // (Heal runs after Show)
    PURR_CHECK(fx->waited == (t < 6 ? 0 : 1003));
    if (t == 3) return;
    PURR_CHECK(fx->marks == 4000 + four);
    PURR_CHECK(fx->toldHp == 4000 + four);
    // A handler reads what's kept as the match has it, beside the event's own
    PURR_CHECK(fx->heardKept == ((one + t) * 100 + three + t) * 100 + four + (four < 4 * t ? 12 : t));
    const purr_str kept = purr_text_view(fx->keptName);
    PURR_CHECK(kept.bytes == 5 && memcmp(kept.ptr, "row 1", 5) == 0);
    // One that's told of as it goes is there for its handler, and gone after
    const bool lost = was->lost;
    PURR_CHECK(fx->lostHp == (lost ? 16 : 0) && fx->lostLater == (lost ? 1 : 0));
    const int left = (one * 100 + three) * 100 + four, added = 90 * (t - 9); // The match's own list from then on: a row comes, and one goes
    PURR_CHECK(fx->leftHp == (!lost ? 0 : t == 8 ? left : t < 12 ? left * 100 + added : (one * 100 + three) * 100 + added));
}

// `apart`: some ticks go by with no frame, among them the one after which another object has the slot of the one that went
static void play(const bool apart)
{
    static purr_world world, before, old[3];
    static purr_local local, again;
    static purr_views views;
    seen was = {0};
    purr_local_init(&local);
    purr_world_init(&world, 1.0f);
    for (int t = 1; t < 24; t++) {
        purr_event_log events = {0};
        if (t == 7) { // A tick that's played again, as a guess that was wrong is
            purr_world_copy(&before, &world);
            purr_world_tick(&world);
            purr_world_copy(&world, &before);
        }
        purr_world_tick_events(&world, NULL, &events);
        purr_world_copy(&old[t % 3], &world);
        const bool shown = !apart || t < 5 || (t != 8 && t != 9 && t != 15);
        if (shown) {
            purr_local_events(&local, &events);
            const purr_world *verified = t > 2 ? &old[(t + 1) % 3] : &world; // Two ticks ago
            was.lost |= t == 8;
            const uint64_t hash = purr_world_hash(&world), sure = purr_world_hash(verified);
            purr_frame(&world, NULL, 1, verified, NULL, 1, &local, &views);
            PURR_CHECK(purr_world_hash(&world) == hash && purr_world_hash(verified) == sure);
            check_frame(&local, &was, t, t > 2 ? t - 2 : t);
        }
        purr_event_log_free(&events);
        if (t == 5 || t == 11) { // Packed as a task waits with one, and once some are gone
            const uint32_t size = purr_local_pack(&local, NULL, 0);
            uint8_t *bytes = malloc(size);
            PURR_REQUIRE(bytes);
            PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
            PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
            free(bytes);
            purr_local_free(&local);
            local = again;
            memset(&again, 0, sizeof again);
        }
        if (t == 14) { // The world as another machine has it, from its bytes: its objects are the same ones
            const uint32_t size = purr_world_pack(&world, NULL, 0);
            uint8_t *bytes = malloc(size);
            PURR_REQUIRE(bytes);
            PURR_CHECK(purr_world_pack(&world, bytes, size) == size);
            const uint64_t hash = purr_world_hash(&world);
            PURR_REQUIRE(purr_world_unpack(&world, bytes, size));
            PURR_CHECK(purr_world_hash(&world) == hash);
            free(bytes);
        }
    }
    // With no match there's nothing of it left
    purr_frame(NULL, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Fx.seenHp == 0 && local.Fx.id == 0);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&before);
    for (int i = 0; i < 3; i++) purr_world_free(&old[i]);
}

PURR_TEST(objects_kept)
{
    purr_debug_log_to(hear);
    play(false);
    PURR_CHECK(gone == 7 && changed >= 1 && said == gone + changed); // Each once, however often
    play(true);
    purr_debug_log_to(NULL);
    PURR_CHECK(said == gone + changed);
}
