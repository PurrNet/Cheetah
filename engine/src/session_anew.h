// Private to session.c, which includes it. The predicted ticks run again beside the ones in use, a few an update.
//
// Where predicted ticks leave out what's far, a confirmed tick that leaves what's near as predicted keeps the ones after
// it, with what's far as old as it was (`far_since`). Every FAR_STALE_SECONDS they run again for that alone, all in one
// update, which then costs several times what the ones around it do. Where that's more than an update may lose
// (purr_client_desc.resim_budget), they stay in use a while longer, while others are run from the world confirmed then:
// from there on both have each tick confirmed compared with theirs. Once those have caught up they take the first ones'
// place, as after any run of the predicted ticks again: what they sent is heard then, and views are corrected.
//
// Their worlds are copies as any, so they share the pages that neither wrote.
#pragma once

typedef struct anew_heard { // What a tick sent, for when it takes its place
    uint32_t tick; // UINT32_MAX for none
    bool owned;
    purr_event_log run, own; // As purr_heard_tick's
} anew_heard;

struct anew {
    bool runs;
    bool in_place;     // The client's fields are this run's for now, and its own are here (anew_turn)
    uint32_t checked;  // The confirmed tick this run is known to be right up to
    uint32_t ring;
    void **worlds;
    anew_heard *heard;
    uint32_t *sent;    // arrivals.sent
    bool *pulled;      // arrivals.pulled
    // purr_client's, by their names there
    uint32_t ahead, far_from, far_carry, far_since, let_go, input_guessed;
    purr_player_set near_players;
};

static bool anew_runs(const purr_client *c)
{
    return c->anew && c->anew->runs;
}

static bool anew_turned(const purr_client *c)
{
    return c->anew && c->anew->in_place;
}

static void anew_free(purr_client *c)
{
    struct anew *b = c->anew;
    if (!b) return;
    for (uint32_t i = 0; i < b->ring; i++) {
        free_world(c->game, b->worlds[i]);
        free(b->worlds[i]);
        purr_event_log_free(&b->heard[i].run);
        purr_event_log_free(&b->heard[i].own);
    }
    free(b->worlds);
    free(b->heard);
    free(b->sent);
    free(b->pulled);
    free(b);
    c->anew = NULL;
}

// Nothing runs beside: the memory its worlds had goes back, but for the room for others
static void anew_drop(purr_client *c)
{
    struct anew *b = c->anew;
    if (!b || !b->runs) return;
    b->runs = false;
    for (uint32_t i = 0; i < b->ring; i++) {
        free_world(c->game, b->worlds[i]);
        purr_event_log_clear(&b->heard[i].run);
        purr_event_log_clear(&b->heard[i].own);
        b->heard[i].tick = UINT32_MAX;
    }
}

#define ANEW_SWAP(a, b) do { __typeof__(a) was = (a); (a) = (b); (b) = was; } while (0)

// The client's predicted ticks are the ones beside from here on, or its own again
static void anew_turn(purr_client *c)
{
    struct anew *b = c->anew;
    b->in_place = !b->in_place;
    ANEW_SWAP(c->worlds, b->worlds);
    ANEW_SWAP(c->ahead, b->ahead);
    ANEW_SWAP(c->far_from, b->far_from);
    ANEW_SWAP(c->far_carry, b->far_carry);
    ANEW_SWAP(c->far_since, b->far_since);
    ANEW_SWAP(c->let_go, b->let_go);
    ANEW_SWAP(c->input_guessed, b->input_guessed);
    ANEW_SWAP(c->near_players, b->near_players);
    if (c->early) c->early->run ^= 1u;
    if (c->arrivals) {
        ANEW_SWAP(c->arrivals->sent, b->sent);
        ANEW_SWAP(c->arrivals->pulled, b->pulled);
    }
}

// The last confirmed tick's world, whichever the client's predicted ticks are now
static const void *confirmed_world(const purr_client *c)
{
    return anew_turned(c) ? c->anew->worlds[c->verified % c->anew->ring] : world_at(c, c->verified);
}

// Whether running the predicted ticks again is more than an update may lose. A few an update are more of them in all, as the
// first ones are confirmed meanwhile: not where they're near what gives the client input delay (adjust_delay)
static bool anew_pays(const purr_client *c)
{
    if (anew_runs(c)) return true;
    if (c->ahead <= c->verified + 2u) return false;
    if (c->desc.resim_budget < 0.0) return true;
    if (!c->desc.now_ns || c->tick_cost <= 0.0 || c->resim_load > resim_budget(c) * 0.5) return false;
    const double first = rerun_first_cost(c);
    const double all = (first > 0.0 ? first : c->tick_cost) + (double)(c->ahead - c->verified - 1u) * c->tick_cost;
    return all > resim_budget(c);
}

// From the confirmed world, with none of its ticks run yet
static void anew_start(purr_client *c)
{
    const purr_game *g = c->game;
    if (c->anew && c->anew->ring != c->ring) anew_free(c);
    if (!c->anew) {
        struct anew *made = c->anew = purr_alloc_zeroed(1, sizeof *made);
        made->ring = c->ring;
        made->worlds = purr_alloc_zeroed(c->ring, sizeof *made->worlds);
        made->heard = purr_alloc_zeroed(c->ring, sizeof *made->heard);
        for (uint32_t i = 0; i < c->ring; i++) {
            made->worlds[i] = purr_alloc_zeroed(1, g->world_size);
            made->heard[i].tick = UINT32_MAX;
        }
    }
    struct anew *b = c->anew;
    anew_drop(c);
    b->runs = true;
    b->checked = b->ahead = b->far_since = c->verified;
    b->far_from = b->far_carry = b->let_go = b->input_guessed = UINT32_MAX;
    b->near_players = (purr_player_set){0};
    g->copy_world(b->worlds[c->verified % c->ring], world_at(c, c->verified));
    if (c->arrivals) {
        const uint32_t room = c->arrivals->sent_room;
        if (!b->sent) b->sent = purr_alloc(room * sizeof *b->sent);
        if (!b->pulled) b->pulled = purr_alloc(room * sizeof *b->pulled);
        memcpy(b->sent, c->arrivals->sent, room * sizeof *b->sent);
        memcpy(b->pulled, c->arrivals->pulled, room * sizeof *b->pulled);
    }
    if (c->early) c->early->from[c->early->run ^ 1u] = UINT32_MAX;
}

// The tick just confirmed left the predicted ones in use as they are. The ones beside start here where those are as old as
// they may get, or again where they had what's near otherwise, or hadn't come this far
static void anew_confirmed(purr_client *c)
{
    struct anew *b = c->anew;
    const uint32_t tick = c->verified;
    if (b && b->runs) {
        bool stand = b->ring == c->ring && b->checked + 1u == tick && b->ahead > tick && b->far_from < tick;
        if (stand) {
            const void *confirmed = world_at(c, tick);
            anew_turn(c);
            stand = keep_near(c, world_at(c, tick), confirmed, tick);
            anew_turn(c);
        }
        if (stand) {
            b->far_from = b->checked = tick;
            if (c->arrivals) b->sent[tick % c->arrivals->sent_room] = c->arrivals->sent[tick % c->arrivals->sent_room];
        } else anew_start(c);
    } else if ((double)(tick - c->far_since) > FAR_STALE_SECONDS * (double)c->tick_rate) anew_start(c);
}

// The log a tick run beside records into: NULL where nobody listens
static purr_event_log *anew_hearing(purr_client *c, const uint32_t tick)
{
    if (!c->desc.events || !c->desc.events->taken) return NULL;
    anew_heard *h = &c->anew->heard[tick % c->anew->ring];
    h->tick = tick;
    h->owned = false;
    purr_event_log_clear(&h->run);
    purr_event_log_clear(&h->own);
    return &h->run;
}

static purr_event_log *anew_own(purr_client *c, const uint32_t tick)
{
    anew_heard *h = &c->anew->heard[tick % c->anew->ring];
    h->owned = true;
    return &h->own;
}

// They're level with the ones in use, and take their place
static void anew_takes_over(purr_client *c)
{
    struct anew *b = c->anew;
    for (uint32_t t = c->verified; t < c->ahead; t++) {
        const uint32_t slot = (t + 1u) % c->ring;
        capture_view_correction(c, t + 1u);
        preserve_view_slot(c, t + 1u);
        ANEW_SWAP(c->worlds[slot], b->worlds[slot]);
        finish_view_rewrite(c, t + 1u);
        anew_heard *h = &b->heard[t % b->ring];
        purr_event_log *events = h->tick == t ? purr_hearing_begin(&c->hearing, t) : NULL;
        if (!events) continue;
        purr_event_log_take(events, &h->run);
        if (h->owned) purr_event_log_take(purr_hearing_own(&c->hearing, t), &h->own);
        purr_hearing_end(&c->hearing, t);
    }
    ANEW_SWAP(c->worlds, b->worlds); // (The worlds are in place already: all but them turns)
    anew_turn(c);
    b->in_place = false;
    anew_drop(c);
}

// Runs some more of them, after an update that ran `ran` of those in use: so many that they gain on those, and as many as
// an update may lose
static void anew_go_on(purr_client *c, const uint32_t ran)
{
    const purr_game *g = c->game;
    struct anew *b = c->anew;
    if (!anew_runs(c)) return;
    // (Those in use may have run again from the confirmed world meanwhile, for the others' inputs)
    if (b->checked != c->verified || b->ring != c->ring || c->stale_pending || c->ahead <= c->verified || c->far_since >= b->far_since) {
        anew_drop(c);
        return;
    }
    const uint32_t to = c->ahead;
    const double afforded = c->tick_cost > 0.0 ? resim_budget(c) / c->tick_cost : 1.0;
    uint32_t n = 2u * ran > 1u ? 2u * ran : 1u;
    if (afforded >= (double)n + 1.0) n = afforded < 64.0 ? (uint32_t)afforded : 64u;
    purr_profile *profile = c->desc.jobs ? c->desc.jobs->profile : NULL;
    const uint64_t began = profile ? purr_time_now_ns() : 0u;
    if (profile) profile->again = true;
    c->rerunning = c->desc.now_ns != NULL;
    c->rerun_tick = 1u; // What a rollback's first tick costs is another thing
    c->rerun_at = c->now;
    ghosts_timed(c);
    anew_turn(c);
    if (c->ahead > to) c->ahead = to; // The clock went back
    // What came of the others' inputs since, and who's back within the guess, has ticks run again here too (keep_guessing)
    const uint32_t from = guessed_otherwise(c, early_from(c));
    if (from < c->ahead) {
        // Here the confirmed tick is still as they predicted it, with what's far as old as they are
        if (from == c->verified) g->copy_world(world_at(c, from), b->worlds[from % b->ring]);
        forget_from(c, from);
        c->ahead = from;
    }
    bool runs = true;
    for (; runs && n && c->ahead < to; n--) {
        const uint32_t t = c->ahead;
        // Where the ones in use got further than these can, they're wrong
        runs = !finished_at(c, t) && !(g->prepare_pending && g->prepare_pending(world_at(c, t)));
        if (!runs) break;
        g->copy_world(world_at(c, t + 1u), world_at(c, t));
        run_predicted_in(c, world_at(c, t + 1u), t, false);
        c->ahead++;
        c->again++;
    }
    const bool level = c->ahead == to;
    anew_turn(c);
    c->rerunning = false;
    if (profile) {
        profile->again = false;
        profile_rollback(c, profile, began);
    }
    if (!runs) predict_again(c);
    else if (level) anew_takes_over(c);
}
