// The profiler window every engine shows (purr/profile_window.h): the last second is the last one the match was
// measured in, however long it's been paused, not recorded or over. Times are made up, never measured.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "purr/profile_window.h"
#include "purr/time.h"
#include "purr_test.h"

#define MS UINT64_C(1000000)

typedef struct game {
    purr_profile p;
    purr_profile_window w;
    uint32_t frame;
} game;

// Frames, 60 a second, with the match's ticks, 20 a second, where it isn't paused: Move takes 1 ms, Hit 2 ms every
// other tick, and what follows them half a millisecond; a view runs twice a frame, 3 ms each
static void run(game *g, const double seconds, const bool paused)
{
    static const purr_profile_source systems[] = {{"Ball.Move", "Ball.cs", 7, 9}, {"Ball.Hit", "Ball.cs", 12, 9}, {"Never", NULL, 0, 0}};
    static const purr_profile_source views[] = {{"Ball.Show", "Ball.cs", 20, 9}};
    const uint32_t frames = (uint32_t)(seconds * 60.0 + 0.5);
    for (uint32_t i = 0; i < frames; i++) {
        purr_profile_window_frame(&g->w, &g->p, 1.0 / 60.0);
        purr_profile_sources(&g->p.systems, 3u, systems);
        purr_profile_sources(&g->p.views, 1u, views);
        if (!paused && ++g->frame % 3u == 0u) {
            purr_profile_add(&g->p.systems, 0, "Ball.Move", 0, 1 * MS);
            if (g->p.ticks % 2u) purr_profile_add(&g->p.systems, 1, "Ball.Hit", 0, 2 * MS);
            g->p.systems_ms += g->p.ticks % 2u ? 3.0 : 1.0;
            g->p.changes_ms += 0.5;
            g->p.ticks++;
        }
        for (uint32_t n = 0; n < 2u; n++) purr_profile_add(&g->p.views, 0, "Ball.Show", 0, 3 * MS);
    }
}

static void end(game *g)
{
    purr_profile_window_free(&g->w);
    purr_profile_free(&g->p);
}

// The bytes, as embed.h lays them out
typedef struct shown_row {
    double ms, share;
    uint32_t line, column;
    char name[32], file[32], words[5][16]; // ms, %, ms a run, last ms, runs
} shown_row;

typedef struct shown {
    uint32_t version, number, state, ticks, again, rollbacks, frames;
    double seconds, systems_ms, after_ms, again_ms, rollback_ms;
    char summary[256], rolled[256], highest[64];
    uint32_t bars, systems, views;
    double bar[80];
    shown_row rows[8];
    bool any;
} shown;

static const uint8_t *at;

static void take(void *out, const uint32_t n)
{
    memcpy(out, at, n);
    at += n;
}

static void take_text(char *out, const uint32_t room)
{
    uint16_t n;
    take(&n, sizeof n);
    PURR_REQUIRE(n < room);
    take(out, n);
    out[n] = '\0';
}

static uint32_t take_rows(shown_row *rows)
{
    uint32_t count = 0;
    take(&count, 4);
    for (uint32_t i = 0; i < count; i++) {
        take(&rows[i].ms, 8);
        take(&rows[i].share, 8);
        take(&rows[i].line, 4);
        take(&rows[i].column, 4);
        take_text(rows[i].name, sizeof rows[i].name);
        take_text(rows[i].file, sizeof rows[i].file);
        for (uint32_t n = 0; n < 5u; n++) take_text(rows[i].words[n], sizeof rows[i].words[n]);
    }
    return count;
}

static shown show(game *g, const double seconds)
{
    shown s;
    memset(&s, 0, sizeof s);
    uint32_t size = 1;
    const uint8_t *bytes = purr_profile_window_of(&g->w, &g->p, seconds, &size);
    PURR_CHECK((bytes != NULL) == (size != 0u));
    if (!bytes) return s;
    s.any = true;
    at = bytes;
    take(&s.version, 28);
    take(&s.seconds, 40);
    take_text(s.summary, sizeof s.summary);
    take_text(s.rolled, sizeof s.rolled);
    take_text(s.highest, sizeof s.highest);
    take(&s.bars, 4);
    if (s.bars <= 80u) take(s.bar, s.bars * 8u);
    s.systems = take_rows(s.rows);
    s.views = take_rows(s.rows + s.systems);
    PURR_CHECK(at == bytes + size);
    return s;
}

static double rate(const shown *s)
{
    return s->ticks / s->seconds;
}

// Ticks a second in the last one kept
static double rate_now(game *g)
{
    const shown s = show(g, 1.0);
    return s.any ? rate(&s) : 0.0;
}

static bool about(const double a, const double b, const double by)
{
    return fabs(a - b) <= by;
}

// A tick's time is over its ticks and a view's over its frames, whatever each ran: Hit in every other tick, Show twice a
// frame. A row that didn't run is there, with nothing
PURR_TEST(profile_window_is_a_tick_a_frame_and_a_run)
{
    game g = {0};
    PURR_CHECK(!show(&g, 1.0).any);
    run(&g, 0.1, false);
    PURR_CHECK(!show(&g, 1.0).any); // One read: nothing to subtract
    run(&g, 5.0, false);
    const shown s = show(&g, 1.0);
    PURR_CHECK(s.any && s.version == 1u && s.state == 0u);
    PURR_CHECK(about(s.seconds, 1.0, 0.02) && about(rate(&s), 20.0, 1.0) && about(s.frames, 60.0, 1.0));
    PURR_REQUIRE(s.systems == 3u && s.views == 1u);
    const shown_row *move = &s.rows[0], *hit = &s.rows[1], *never = &s.rows[2], *view = &s.rows[3];
    PURR_CHECK(strcmp(move->name, "Ball.Move") == 0 && strcmp(move->file, "Ball.cs") == 0 && move->line == 7u && move->column == 9u);
    PURR_CHECK(strcmp(move->words[0], "1.00") == 0 && strcmp(move->words[2], "1.00") == 0 && strcmp(move->words[4], "1.00") == 0);
    PURR_CHECK(strcmp(move->words[1], "50.0") == 0 && about(move->share, 0.5, 1e-9));
    PURR_CHECK(strcmp(hit->name, "Ball.Hit") == 0 && about(hit->ms, 1.0, 1e-9));
    PURR_CHECK(strcmp(hit->words[0], "1.00") == 0 && strcmp(hit->words[2], "2.00") == 0 && strcmp(hit->words[4], "0.50") == 0);
    PURR_CHECK(strcmp(never->name, "Never") == 0 && !never->file[0] && never->ms == 0.0 && strcmp(never->words[4], "0.00") == 0);
    PURR_CHECK(strcmp(view->name, "Ball.Show") == 0 && about(view->ms, 6.0, 1e-9));
    PURR_CHECK(strcmp(view->words[0], "6.00") == 0 && strcmp(view->words[2], "3.00") == 0 && strcmp(view->words[4], "2.00") == 0);
    PURR_CHECK(strcmp(view->words[1], "100.0") == 0 && strcmp(view->words[3], "3.00") == 0);
    PURR_CHECK(strcmp(s.summary, "20 ticks a second, 2.50 ms a tick: systems 2.00 ms, then 0.500 ms for adds, removes, handlers and tasks") == 0);
    PURR_CHECK(strcmp(s.rolled, "Rollbacks: none") == 0);
    PURR_CHECK(s.bars >= 18u && strncmp(s.highest, "Highest bar: 2.", 15) == 0);
    end(&g);
}

// The span asked for is the span shown: a second, five, and all since the clear, further back than the seconds kept
PURR_TEST(profile_window_spans)
{
    game g = {0};
    run(&g, 30.0, false);
    PURR_CHECK(about(show(&g, 1.0).seconds, 1.0, 0.02));
    PURR_CHECK(about(show(&g, 5.0).seconds, 5.0, 0.02));
    PURR_CHECK(about(show(&g, 0.0).seconds, 29.75, 0.3));
    PURR_CHECK(show(&g, 0.0).bars <= 66u);
    purr_profile_window_clear(&g.w);
    PURR_CHECK(!show(&g, 0.0).any && !show(&g, 1.0).any); // Nothing since
    run(&g, 40.0, false);
    const shown s = show(&g, 0.0);
    PURR_CHECK(about(s.seconds, 40.0, 0.3) && about(s.ticks, 800.0, 6.0)); // From the clear, past the seconds kept
    PURR_CHECK(about(show(&g, 5.0).seconds, 5.0, 0.02));
    end(&g);
}

// The same numbers have the same number of theirs, so a window writes its rows again only where they're others
PURR_TEST(profile_window_says_when_it_changed)
{
    game g = {0};
    run(&g, 2.0, false);
    const uint32_t number = show(&g, 1.0).number;
    PURR_CHECK(show(&g, 1.0).number == number && show(&g, 5.0).number == number);
    run(&g, 0.3, false);
    PURR_CHECK(show(&g, 1.0).number != number);
    end(&g);
}

PURR_TEST(profile_window_keeps_its_numbers_through_a_pause)
{
    game g = {0};
    run(&g, 5.0, false);
    PURR_CHECK(about(rate_now(&g), 20.0, 1.5));
    run(&g, 0.1, false);
    run(&g, 1.0, true); // The quarter second it began in isn't among them
    const shown paused = show(&g, 1.0);
    PURR_CHECK(paused.state == 1u && about(rate(&paused), 20.0, 1.5));
    run(&g, 60.0, true);
    const shown later = show(&g, 1.0);
    PURR_CHECK(later.number == paused.number && later.ticks == paused.ticks && later.bars == paused.bars);
    run(&g, 0.6, false);
    const shown on = show(&g, 1.0);
    PURR_CHECK(on.state == 0u && on.number != paused.number && about(rate(&on), 20.0, 5.5));
    run(&g, 2.0, false);
    PURR_CHECK(about(rate_now(&g), 20.0, 1.5));
    end(&g);
}

// Frames that aren't measured (Record is off, the editor is paused) are none of the match's, nor is their time
PURR_TEST(profile_window_leaves_out_what_isnt_measured)
{
    game g = {0};
    run(&g, 5.0, false);
    const shown before = show(&g, 1.0);
    purr_profile_window_hold(&g.w);
    const shown held = show(&g, 1.0);
    PURR_CHECK(held.state == 2u && held.number != before.number && held.ticks == before.ticks);
    purr_profile_window_frame(&g.w, &g.p, 60.0); // The first after a minute
    const shown goes = show(&g, 1.0);
    PURR_CHECK(goes.state == 0u && goes.ticks == before.ticks && goes.seconds == before.seconds);
    run(&g, 1.0, false);
    const shown on = show(&g, 1.0);
    PURR_CHECK(about(rate(&on), 20.0, 1.5) && about(on.frames, 60.0, 2.0) && about(on.seconds, 1.0, 0.02));
    end(&g);
}

PURR_TEST(profile_window_starts_over_with_another_match)
{
    game g = {0};
    run(&g, 5.0, false);
    purr_profile_free(&g.p);
    run(&g, 1.0, false);
    const shown s = show(&g, 0.0);
    PURR_CHECK(s.any && s.seconds < 1.1 && s.bars < 8u && about(rate(&s), 20.0, 2.5));
    end(&g);
}

// A reload that brings another table of systems begins its rows' revisions again: a row counts from nothing there,
// though its place and its revision are those of another
PURR_TEST(profile_window_counts_a_reloaded_row_from_nothing)
{
    game g = {0};
    run(&g, 3.0, false);
    static const purr_profile_source two[] = {{"Other", "Ball.cs", 3, 9}, {"Ball.Move", "Ball.cs", 8, 9}};
    for (uint32_t i = 0; i < 20u; i++) { // A third of a second of them
        purr_profile_sources(&g.p.systems, 2u, two);
        purr_profile_add(&g.p.systems, 0, "Other", 0, 4 * MS);
        purr_profile_add(&g.p.systems, 1, "Ball.Move", 0, 1 * MS);
        g.p.ticks++;
        purr_profile_window_frame(&g.w, &g.p, 1.0 / 60.0);
    }
    const shown s = show(&g, 1.0);
    PURR_REQUIRE(s.systems == 2u);
    PURR_CHECK(strcmp(s.rows[0].name, "Other") == 0 && s.rows[0].ms > 0.0 && s.rows[0].ms < 4.0);
    PURR_CHECK(strcmp(s.rows[0].words[2], "4.00") == 0 && strcmp(s.rows[1].words[2], "1.00") == 0);
    end(&g);
}

// A client's rollbacks: the ticks they run again are among the ticks and said apart from the match's rate, and what they
// cost is all of them, the world restored and copied too. The simulation's time is the ticks run once and them
PURR_TEST(profile_window_says_what_rollbacks_cost)
{
    game g = {0};
    // Two seconds: 20 ticks a second run once, 100 ms of them, and 70 run again, 60 ms, in 10 rollbacks that took 100 whole
    for (uint32_t i = 0; i <= 121u; i++) {
        purr_profile_window_frame(&g.w, &g.p, 1.0 / 60.0);
        if (i % 3u == 0u) {
            g.p.ticks++;
            g.p.systems_ms += 2.0;
            g.p.changes_ms += 0.5;
        }
        if (i % 12u == 0u) {
            g.p.ticks += 7u;
            g.p.ticks_again += 7u;
            g.p.systems_ms += 5.0;
            g.p.changes_ms += 1.0;
            g.p.again_ms += 6.0;
            g.p.rollbacks++;
            g.p.rollback_ms += 10.0;
        }
    }
    const shown s = show(&g, 2.0);
    PURR_CHECK(s.ticks == 110u && s.again == 70u && s.rollbacks == 10u);
    PURR_CHECK(about(s.again_ms, 60.0, 1e-6) && about(s.rollback_ms, 100.0, 1e-6));
    PURR_CHECK(strncmp(s.summary, "20 ticks a second, 1.45 ms a tick", 33) == 0);
    PURR_CHECK(strcmp(s.rolled, "Rollbacks: 5.0 a second, 10.0 ms each to run 7.0 ticks again. Together 50.0 ms a second, 50% of the simulation's time") == 0);
    end(&g);
}

// What it costs a frame that's recorded, in a game of 200 systems and 100 views: printed, never checked. A frame that
// isn't recorded doesn't come here at all
PURR_TEST(profile_window_costs_a_frame_little)
{
    enum { SYSTEMS = 200, VIEWS = 100, FRAMES = 60 * 60 };
    static char names[SYSTEMS + VIEWS][16];
    static purr_profile_source sources[SYSTEMS + VIEWS];
    for (uint32_t i = 0; i < SYSTEMS + VIEWS; i++) {
        snprintf(names[i], sizeof names[i], "Type%u.Run", i);
        sources[i] = (purr_profile_source){names[i], "Game.cs", i + 1u, 9};
    }
    game g = {0};
    purr_profile_sources(&g.p.systems, SYSTEMS, sources);
    purr_profile_sources(&g.p.views, VIEWS, sources + SYSTEMS);
    uint64_t frames_ns = 0, most_ns = 0, asked_ns = 0;
    uint32_t asked = 0;
    for (uint32_t frame = 0; frame < FRAMES; frame++) {
        for (uint32_t i = 0; frame % 3u == 0u && i < SYSTEMS; i++) purr_profile_add(&g.p.systems, i, names[i], 0, (i + 1u) * 1000u);
        g.p.ticks += frame % 3u == 0u;
        for (uint32_t i = 0; i < VIEWS; i++) purr_profile_add(&g.p.views, i, names[SYSTEMS + i], 0, (i + 1u) * 1000u);
        const uint64_t from = purr_time_now_ns();
        purr_profile_window_frame(&g.w, &g.p, 1.0 / 60.0);
        const uint64_t took = purr_time_now_ns() - from;
        frames_ns += took;
        if (took > most_ns) most_ns = took;
        if (frame % 15u == 0u) { // As often as a window draws again
            uint32_t size = 0;
            const uint64_t ask = purr_time_now_ns();
            (void)purr_profile_window_of(&g.w, &g.p, 1.0, &size);
            asked_ns += purr_time_now_ns() - ask;
            asked++;
        }
    }
    uint32_t size = 0;
    PURR_CHECK(purr_profile_window_of(&g.w, &g.p, 1.0, &size) != NULL && size > (SYSTEMS + VIEWS) * 24u);
    printf("[measured] the profiler's window, 200 systems and 100 views: %.3f us a frame (%.1f us the longest), %.1f us each time it's shown\n",
           (double)frames_ns / FRAMES / 1000.0, (double)most_ns / 1000.0, (double)asked_ns / asked / 1000.0);
    end(&g);
}
