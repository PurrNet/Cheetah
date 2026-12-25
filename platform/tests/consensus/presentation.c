#include "presentation.h"
#include "trace.h"

#include <stdio.h>
#include <stdlib.h>

struct cr_presentation {
    purr_local local;
    purr_event_log events;
    purr_views views;
    int32_t prior_order, prior_boosts;
    int32_t skipped, guess_offset;
    bool live_clock, skipped_boost;
};

cr_presentation *cr_presentation_create(uint32_t slot)
{
    cr_presentation *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    purr_local_init(&p->local);
    const purr_player_id player = slot == UINT32_MAX ? (purr_player_id){0} : purr_player_from_index((int32_t)slot);
    purr_local_set_session(&p->local, PURR_SESSION_CONNECTED, player, 0, false, false, "");
    p->events.taken = true; // Listen from the very first prediction, including ticks reused later.
    return p;
}

void cr_presentation_destroy(cr_presentation *p)
{
    if (!p) return;
    purr_local_free(&p->local);
    purr_event_log_free(&p->events);
    free(p);
}

purr_event_log *cr_presentation_events(cr_presentation *p) { return &p->events; }
purr_local *cr_presentation_local(cr_presentation *p) { return &p->local; }

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "presentation at %u: %s\n", view.verified_tick, #expr); return false; \
} } while (0)

// The handlers hear the exact tick that produced the effect. A verified view can still
// be interpolating an older pair of endpoints. Check each against its own source.
static bool show(cr_presentation *p, purr_view_worlds view, const purr_world *const *applied, uint32_t count)
{
    const purr_world *shown = view.verified;
    CHECK(view.current && shown && (uint32_t)shown->Time.tick == view.verified_tick);
    const Board *board = &p->local.Board;
    const uint32_t capacity = sizeof board->through.at / sizeof board->through.at[0];
    CHECK(count <= capacity);
    const int32_t before = board->received;
    const int32_t boosted = board->boosted, empty = board->empty, finishes = board->finishes;
    const int32_t end = count ? applied[count - 1u]->Race.ticks : 0;
    // Two display frames for one update must consume the log only once.
    const purr_devices devices = {0};
    for (unsigned pass = 0; pass < 2; pass++) {
        const int32_t views = board->views;
        purr_views_begin(&p->views, &devices);
        purr_local_events(&p->local, &p->events);
        CHECK(!p->events.size && !p->events.count);
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous,
                   view.verified_alpha, &p->local, &p->views);
        CHECK(board->views == views + 1 && board->displayed == shown->Race.ticks);
        CHECK(board->shownOrder == shown->Race.order && board->shownBoosts == shown->Race.boosts);
        CHECK(board->shownWinner.id == shown->Race.winner.id && board->shownScore == shown->Race.best);
        CHECK(board->received == before + (int32_t)count && board->applied == board->received);
        CHECK(board->finishes == finishes + (end == CR_TICKS));
        if (!board->finishes) CHECK(!board->winner.id && !board->score);
        int32_t order = p->prior_order, boosts = p->prior_boosts;
        int32_t expect_empty = empty, expect_boosted = boosted;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t index = ((uint32_t)before + i) % capacity;
            const int32_t tick = end - (int32_t)count + (int32_t)i + 1;
            // ShowRace captures the state before end-of-tick commands. Its
            // values must follow the preceding handler's exact applied rows,
            // even if prediction has already recycled that world.
            CHECK(board->through.at[index] == tick);
            CHECK(board->order.at[index] == order && board->boosts.at[index] == boosts);
            if (tick == 44) {
                if (boosts) expect_boosted++;
                else { CHECK(p->live_clock); expect_empty++; }
            }
            order = board->appliedOrder.at[index];
            boosts = board->appliedBoosts.at[index];
            if (applied[i]) {
                const Race *race = &applied[i]->Race;
                CHECK(race->ticks == tick && order == race->order && boosts == race->boosts);
                if (tick == CR_TICKS)
                    CHECK(race->winner.id && board->winner.id == race->winner.id && board->score == race->best);
            }
        }
        CHECK(board->empty == expect_empty && board->boosted == expect_boosted);
    }
    if (count) {
        p->prior_order = applied[count - 1u]->Race.order;
        p->prior_boosts = applied[count - 1u]->Race.boosts;
    }
    return true;
}

bool cr_present_attach(cr_presentation *p, const purr_world *world)
{
    const Board *board = &p->local.Board;
    const int32_t tick = world->Race.ticks;
    const purr_view_worlds view = {.current = world, .alpha = 1, .verified = world,
                                   .verified_alpha = 1, .verified_tick = (uint32_t)tick};
    CHECK(!p->events.size && !p->events.count && tick >= board->received);
    p->live_clock = true;
    p->skipped_boost = tick >= 44 && !board->boosted && !board->empty;
    p->skipped = tick - board->received;
    p->guess_offset = tick - board->guesses;
    p->prior_order = world->Race.order;
    p->prior_boosts = world->Race.boosts;
    return show(p, view, NULL, 0);
}

bool cr_present_client(cr_presentation *p, purr_view_worlds view, const purr_world *const *applied,
                       uint32_t count, uint32_t settled)
{
    CHECK(view.verified_tick <= settled && count <= settled);
    // Each tick sends one progress line, with a second effect on the correction and finish ticks.
    uint32_t at = 0, next = settled - count;
    for (const purr_heard *e; (e = purr_event_log_next(&p->events, &at));) {
        if (e->as == PURR_HEARD_PREDICTED) continue;
        CHECK(e->as == PURR_HEARD_VERIFIED && next < settled && e->tick == next);
        if (next == 43 || next == CR_TICKS - 1) {
            const purr_heard *extra = purr_event_log_next(&p->events, &at);
            CHECK(extra && extra->as == PURR_HEARD_VERIFIED && extra->tick == next);
        }
        next++;
    }
    CHECK(next == settled && show(p, view, applied, count));
    const Board *board = &p->local.Board;
    const purr_world *tip = view.current;
    CHECK((uint32_t)(board->received + p->skipped) == settled);
    CHECK(board->guesses + p->guess_offset == tip->Race.ticks);
    if (p->live_clock) CHECK(board->guessedEmpty <= (tip->Race.ticks >= 44));
    else CHECK(board->guessedEmpty == (tip->Race.ticks >= 44));
    CHECK(board->boosted + board->empty == (settled >= 44 && !p->skipped_boost));
    CHECK(board->finishes == (settled == CR_TICKS));
    return true;
}

bool cr_present_settled(cr_presentation *p, const purr_world *world, bool live)
{
    const purr_view_worlds view = {.current = world, .alpha = 1, .verified = world,
                                   .verified_alpha = 1, .verified_tick = (uint32_t)world->Time.tick};
    if (!live) {
        CHECK(!p->events.count && !p->events.size);
        p->prior_order = world->Race.order;
        p->prior_boosts = world->Race.boosts;
    }
    CHECK(show(p, view, &world, live ? 1u : 0u));
    const Board *board = &p->local.Board;
    CHECK(board->guesses == board->received && !board->guessedEmpty);
    return true;
}
