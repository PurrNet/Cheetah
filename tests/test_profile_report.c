// Machine reports use real clocks only for frame sample counts. Named costs
// and the samples of ticks beside frames below are fabricated, so no assertion
// depends on speed.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/json.h"
#include "purr/profile_report.h"
#include "purr_test.h"

#define REPORT_MS UINT64_C(1000000)

static purr_json report_json(const char *text)
{
    purr_json j;
    purr_json_begin(&j, purr_str_from_cstr(text));
    return j;
}

static purr_json field(purr_json j, const char *name)
{
    PURR_CHECK(purr_json_object(&j));
    int32_t found;
    while ((found = purr_json_field(&j, &name, 1)) != PURR_JSON_DONE) {
        if (found == 0) return j;
        if (!purr_json_skip(&j)) break;
    }
    PURR_CHECK(found == 0);
    j.failed = true;
    return j;
}

static purr_json item(purr_json j, const uint32_t index)
{
    PURR_CHECK(purr_json_array(&j));
    for (uint32_t i = 0; i <= index; i++) {
        if (!purr_json_item(&j, 0)) {
            PURR_CHECK(false);
            j.failed = true;
            return j;
        }
        if (i == index) return j;
        PURR_CHECK(purr_json_skip(&j));
    }
    return j;
}

static uint32_t array_count(purr_json j)
{
    uint32_t n = 0;
    PURR_CHECK(purr_json_array(&j));
    while (purr_json_item(&j, 0)) {
        n++;
        if (!purr_json_skip(&j)) break;
    }
    PURR_CHECK(!j.failed);
    return n;
}

static double number(purr_json j)
{
    double n = NAN;
    PURR_CHECK(purr_json_double(&j, &n));
    return n;
}

static bool boolean(purr_json j)
{
    bool value = false;
    PURR_CHECK(purr_json_bool(&j, &value));
    return value;
}

static bool null_value(purr_json j)
{
    return purr_json_null(&j);
}

static bool text_is(purr_json j, const char *expected)
{
    const uint64_t mark = purr_scratch_mark();
    purr_text text;
    const bool ok = purr_json_text(&j, &text);
    const purr_str view = ok ? purr_text_view(text) : PURR_STR_EMPTY;
    const bool same = ok && (size_t)view.bytes == strlen(expected) && memcmp(view.ptr, expected, (size_t)view.bytes) == 0;
    purr_scratch_reset(mark);
    return same;
}

static char *written(const purr_profile_report *report, const purr_profile_report_info *info)
{
    // WASI exposes the working directory, not the system temporary directory.
    // Exclusive creation avoids interfering with another concurrently run test.
    char path[96];
    FILE *file = NULL;
    for (uint32_t attempt = 0; attempt < 32u && !file; attempt++) {
        snprintf(path, sizeof path, "profile-report-test-%016llx-%u.tmp", (unsigned long long)purr_time_now_ns(),
                 (unsigned)attempt);
        file = fopen(path, "w+bx");
    }
    PURR_CHECK(file != NULL);
    if (!file) return NULL;
    bool ok = purr_profile_report_write(report, file, info) && fflush(file) == 0 && fseek(file, 0, SEEK_END) == 0;
    const long bytes = ok ? ftell(file) : -1;
    PURR_CHECK(bytes >= 0 && bytes < 16 * 1024 * 1024);
    if (bytes < 0 || bytes >= 16 * 1024 * 1024) ok = false;
    char *text = ok ? malloc((size_t)bytes + 1u) : NULL;
    if (text) {
        ok = fseek(file, 0, SEEK_SET) == 0 && fread(text, 1, (size_t)bytes, file) == (size_t)bytes;
        text[bytes] = '\0';
    } else ok = false;
    PURR_CHECK(fclose(file) == 0);
    PURR_CHECK(remove(path) == 0);
    PURR_CHECK(ok);
    if (!ok) { free(text); return NULL; }
    purr_json j = report_json(text);
    PURR_CHECK(purr_json_skip(&j) && purr_json_end(&j));
    return text;
}

PURR_TEST(profile_report_empty_has_unknown_timings_and_run_metadata)
{
    purr_profile_report report = {0};
    uint8_t simulation[32] = {0};
    simulation[0] = 0xab;
    simulation[31] = 0xcd;
    const purr_profile_report_info info = {
        .title = "Grass \"canopy\"\nnight", .compiler = "fixture\\clang",
        .simulation = simulation, .layout_hash = UINT64_C(0x123456789abcdef0),
        .total_frames = 12, .warmup = 20, .threads = 4, .width = 640, .height = 360,
        .scale_x = 1.5f, .scale_y = 1.5f, .optimized = true,
    };
    char *text = written(&report, &info);
    PURR_REQUIRE(text);
    const purr_json j = report_json(text);
    PURR_CHECK(text_is(field(j, "schema"), "purr.profile") && number(field(j, "version")) == 1);
    const purr_json metadata = field(j, "metadata"), frames = field(j, "frames");
    PURR_CHECK(text_is(field(metadata, "title"), info.title));
    PURR_CHECK(text_is(field(metadata, "compiler"), info.compiler));
    PURR_CHECK(text_is(field(metadata, "layout_hash"), "123456789abcdef0"));
    PURR_CHECK(text_is(field(metadata, "simulation_id"), "ab000000000000000000000000000000000000000000000000000000000000cd"));
    PURR_CHECK(null_value(field(metadata, "executable_sha256")));
    PURR_CHECK(boolean(field(metadata, "optimized")) && !boolean(field(metadata, "sanitized")));
    PURR_CHECK(number(field(frames, "total")) == 12 && number(field(frames, "warmup_requested")) == 20);
    PURR_CHECK(number(field(frames, "measured")) == 0 && number(field(frames, "first")) == 0 && number(field(frames, "last")) == 0);
    const purr_json cpu = field(j, "cpu_work"), alongside = field(j, "ticks_alongside");
    PURR_CHECK(number(field(cpu, "samples")) == 0 && null_value(field(cpu, "mean_ms")) && null_value(field(cpu, "p95_ms")));
    PURR_CHECK(number(field(alongside, "samples")) == 0 && null_value(field(alongside, "max_ms")));
    PURR_CHECK(array_count(field(j, "systems")) == 0 && array_count(field(j, "views")) == 0);
    PURR_CHECK(number(field(field(j, "limits"), "dropped_timing_observations")) == 0);
    PURR_CHECK(!report.state); // Serializing an empty report leaves it empty.
    free(text);
    purr_profile_report_free(&report);
}

// A method lowered for its class and again for a class derived from it is two systems of one source: one row, which has
// what both took
PURR_TEST(profile_report_adds_up_the_systems_of_one_source)
{
    purr_profile_report report = {0};
    purr_profile p = {0};
    const purr_profile_source systems[3] = {{"Unit.Moves", "game/Unit.cs", 10, 5}, {"Rain", "game/Rain.cs", 4, 5}, {"Unit.Moves", "game/Unit.cs", 10, 5}};
    purr_profile_sources(&p.systems, 3, systems);
    purr_profile_add(&p.systems, 0, systems[0].name, 0, 100 * REPORT_MS);
    purr_profile_add(&p.systems, 2, systems[2].name, 0, 7 * REPORT_MS);
    for (uint32_t frame = 1; frame <= 3; frame++) {
        purr_profile_report_begin(&report, &p, frame);
        purr_profile_add(&p.systems, 0, systems[0].name, 0, 2 * REPORT_MS);
        purr_profile_add(&p.systems, 1, systems[1].name, 0, REPORT_MS);
        purr_profile_add(&p.systems, 2, systems[2].name, 0, 4 * REPORT_MS);
        purr_profile_report_mark(&report, PURR_FRAME_MATCH);
        purr_profile_report_end(&report, &p);
    }
    purr_profile_free(&p);
    char *text = written(&report, &(purr_profile_report_info){.total_frames = 3});
    PURR_REQUIRE(text);
    const purr_json j = report_json(text), both = item(field(j, "systems"), 0), rain = item(field(j, "systems"), 1);
    PURR_CHECK(text_is(field(field(both, "source"), "file"), "game/Unit.cs"));
    PURR_CHECK(number(field(both, "calls")) == 6 && number(field(both, "total_ms")) == 18);
    PURR_CHECK(number(field(both, "frames")) == 3 && number(field(both, "max_frame_ms")) == 6);
    PURR_CHECK(number(field(rain, "calls")) == 3 && number(field(rain, "total_ms")) == 3);
    free(text);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_excludes_baseline_and_survives_clears)
{
    purr_profile_report report = {0};
    purr_profile p = {0};
    const purr_profile_source system = {"Movement", "game/movement.purr", 10, 1};
    const purr_profile_source view = {"Grass", "game/grass.purr", 24, 6};
    purr_profile_sources(&p.systems, 1, &system);
    purr_profile_sources(&p.views, 1, &view);
    purr_profile_count(&p.workers, 1);
    purr_profile_add(&p.systems, 0, system.name, 0, 20 * REPORT_MS);
    purr_profile_add(&p.views, 0, view.name, 0, 30 * REPORT_MS);
    purr_profile_add(&p.workers, 0, "Mesher.compute", 0, 50 * REPORT_MS);
    p.ticks = 60;
    p.systems_ms = 600;
    p.changes_ms = 60;

    purr_profile_report_begin(&report, &p, 61);
    purr_profile_add(&p.systems, 0, system.name, 0, 2 * REPORT_MS);
    purr_profile_add(&p.systems, 0, system.name, 0, 4 * REPORT_MS);
    purr_profile_add(&p.views, 0, view.name, 0, 10 * REPORT_MS);
    purr_profile_add(&p.workers, 0, "Mesher.compute", 0, REPORT_MS);
    p.ticks += 2;
    p.systems_ms += 4;
    p.changes_ms += 0.5;
    purr_profile_report_mark(&report, PURR_FRAME_MATCH);
    purr_profile_report_end(&report, &p);
    purr_profile_clear(&p); // A clear resets ordinary totals, not cumulative observations.

    purr_profile_report_begin(&report, &p, 62);
    purr_profile_add(&p.systems, 0, system.name, 0, REPORT_MS);
    purr_profile_add(&p.views, 0, view.name, 0, 3 * REPORT_MS);
    p.ticks++;
    p.systems_ms += 1;
    p.changes_ms += 0.25;
    purr_profile_report_end(&report, &p);
    purr_profile_free(&p); // Report sources and totals survive the originating profile.

    char *text = written(&report, &(purr_profile_report_info){.total_frames = 62, .warmup = 60});
    PURR_REQUIRE(text);
    const purr_json j = report_json(text), frames = field(j, "frames");
    PURR_CHECK(number(field(frames, "measured")) == 2 && number(field(frames, "first")) == 61 && number(field(frames, "last")) == 62);
    const purr_json sys = item(field(j, "systems"), 0), grass = item(field(j, "views"), 0);
    PURR_CHECK(number(field(sys, "calls")) == 3 && number(field(sys, "total_ms")) == 7);
    PURR_CHECK(number(field(sys, "frames")) == 2 && number(field(sys, "max_frame_ms")) == 6);
    PURR_CHECK(number(field(sys, "mean_frame_ms")) == 3.5);
    PURR_CHECK(number(field(grass, "calls")) == 2 && number(field(grass, "total_ms")) == 13);
    PURR_CHECK(text_is(field(field(grass, "source"), "file"), "game/grass.purr"));
    const purr_json worker = item(field(j, "workers"), 0);
    PURR_CHECK(number(field(worker, "calls")) == 1 && number(field(worker, "total_ms")) == 1);
    PURR_CHECK(number(field(worker, "mean_frame_ms")) == 0.5);
    const purr_json ticks = field(j, "ticks");
    PURR_CHECK(number(field(ticks, "count")) == 3 && number(field(ticks, "systems_ms")) == 5);
    PURR_CHECK(number(field(ticks, "changes_events_tasks_ms")) == 0.75);
    PURR_CHECK(number(field(field(j, "cpu_work"), "samples")) == 2);
    PURR_CHECK(number(field(field(j, "cpu_work"), "total_ms")) >= 0.0);
    free(text);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_frame_parts_have_a_sample_for_each_measured_frame)
{
    purr_profile_report report = {0};
    purr_profile_report_mark(&report, PURR_FRAME_INPUT); // A mark outside a frame is nothing's
    purr_profile_report_begin(&report, NULL, 1);
    purr_profile_report_mark(&report, PURR_FRAME_INPUT);
    purr_profile_report_mark(&report, PURR_FRAME_MATCH);
    purr_profile_report_mark(&report, PURR_FRAME_VIEWS);
    purr_profile_report_mark(&report, PURR_FRAME_PARTS); // No part of a frame
    purr_profile_report_end(&report, NULL);
    purr_profile_report_begin(&report, NULL, 2); // A frame that marked nothing is all `other`
    purr_profile_report_end(&report, NULL);
    purr_profile_report_mark(&report, PURR_FRAME_VIEWS); // ...and one between frames is nothing's
    purr_profile_report_end(&report, NULL); // An end with no begin measures no frame
    char *text = written(&report, &(purr_profile_report_info){.total_frames = 2});
    PURR_REQUIRE(text);
    const purr_json j = report_json(text), phases = field(j, "cpu_phases"), cpu = field(j, "cpu_work");
    PURR_CHECK(number(field(field(j, "frames"), "measured")) == 2 && number(field(cpu, "samples")) == 2);
    const char *names[PURR_FRAME_PARTS] = {"input", "match", "views", "other"};
    double parts = 0.0;
    for (uint32_t i = 0; i < PURR_FRAME_PARTS; i++) {
        const purr_json part = field(phases, names[i]);
        PURR_CHECK(number(field(part, "samples")) == 2 && number(field(part, "total_ms")) >= 0.0);
        parts += number(field(part, "total_ms"));
    }
    // The parts are the whole of a frame's time, as far as the nine digits a report writes say
    const double whole = number(field(cpu, "total_ms"));
    PURR_CHECK(fabs(parts - whole) <= 1e-6 * (whole > 1.0 ? whole : 1.0));
    free(text);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_owns_distinct_long_names_and_escaped_source_paths)
{
    purr_profile_report report = {0};
    purr_profile p = {0};
    char first[] = "Grass.Very.Long.Namespace.SharedPrefixBeyondThePanelLabel.First";
    char second[] = "Grass.Very.Long.Namespace.SharedPrefixBeyondThePanelLabel.Second";
    char file[] = "C:\\game\\\"grass\"\t\n.purr";
    const purr_profile_source sources[] = {{first, file, 12, 4}, {second, file, 32, 4}};
    purr_profile_sources(&p.views, 2, sources);
    purr_profile_report_begin(&report, &p, 1);
    purr_profile_add(&p.views, 0, first, 0, REPORT_MS);
    purr_profile_add(&p.views, 1, second, 0, 2 * REPORT_MS);
    purr_profile_report_end(&report, &p);
    purr_profile_report_begin(&report, &p, 2);
    purr_profile_add(&p.views, 0, first, 0, 3 * REPORT_MS);
    purr_profile_report_end(&report, &p);
    purr_profile_free(&p);
    memset(first, 'x', sizeof first - 1u);
    memset(second, 'y', sizeof second - 1u);
    memset(file, 'z', sizeof file - 1u);
    char *text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    const purr_json views = field(report_json(text), "views");
    PURR_CHECK(array_count(views) == 2);
    const purr_json a = item(views, 0), b = item(views, 1), source = field(a, "source");
    PURR_CHECK(text_is(field(source, "name"), "Grass.Very.Long.Namespace.SharedPrefixBeyondThePanelLabel.First"));
    PURR_CHECK(text_is(field(field(b, "source"), "name"), "Grass.Very.Long.Namespace.SharedPrefixBeyondThePanelLabel.Second"));
    PURR_CHECK(text_is(field(source, "file"), "C:\\game\\\"grass\"\t\n.purr"));
    PURR_CHECK(number(field(source, "line")) == 12 && number(field(source, "column")) == 4);
    PURR_CHECK(number(field(a, "calls")) == 2 && number(field(a, "total_ms")) == 4);
    PURR_CHECK(number(field(b, "calls")) == 1 && number(field(b, "total_ms")) == 2);
    free(text);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_detects_counter_generations_even_when_new_totals_are_larger)
{
    purr_profile_report report = {0};
    purr_profile p = {0};
    const purr_profile_source sources[] = {{"Grass", "grass.purr", 1, 1}, {"Sky", "sky.purr", 1, 1}};
    purr_profile_sources(&p.views, 1, sources);
    purr_profile_add(&p.views, 0, "Grass", 0, REPORT_MS);
    purr_profile_report_begin(&report, &p, 2);
    // Growing the declaration set resets the profile's old counters. The same
    // source now has larger values than its baseline; subtraction is invalid.
    purr_profile_sources(&p.views, 2, sources);
    purr_profile_add(&p.views, 0, "Grass", 0, 2 * REPORT_MS);
    purr_profile_add(&p.views, 0, "Grass", 0, 2 * REPORT_MS);
    purr_profile_add(&p.views, 1, "Sky", 0, 5 * REPORT_MS);
    purr_profile_report_end(&report, &p);
    char *text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    const purr_json views = field(report_json(text), "views"), grass = item(views, 0);
    PURR_CHECK(array_count(views) == 2);
    PURR_CHECK(number(field(grass, "calls")) == 2 && number(field(grass, "total_ms")) == 4);
    PURR_CHECK(number(field(item(views, 1), "total_ms")) == 5);
    free(text);
    purr_profile_free(&p);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_keeps_replaced_source_locations_separate)
{
    purr_profile_report report = {0};
    purr_profile p = {0};
    purr_profile_source source = {"Grass", "grass.purr", 1, 1};
    purr_profile_sources(&p.views, 1, &source);
    purr_profile_report_begin(&report, &p, 1);
    purr_profile_add(&p.views, 0, source.name, 0, REPORT_MS);
    purr_profile_report_end(&report, &p);
    purr_profile_report_begin(&report, &p, 2);
    source.line = 20;
    purr_profile_sources(&p.views, 1, &source);
    purr_profile_add(&p.views, 0, source.name, 0, 3 * REPORT_MS);
    purr_profile_report_end(&report, &p);
    char *text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    const purr_json views = field(report_json(text), "views"), a = item(views, 0), b = item(views, 1);
    PURR_CHECK(array_count(views) == 2);
    PURR_CHECK(number(field(field(a, "source"), "line")) == 1 && number(field(a, "total_ms")) == 1);
    PURR_CHECK(number(field(field(b, "source"), "line")) == 20 && number(field(b, "total_ms")) == 3);
    free(text);
    purr_profile_free(&p);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_alongside_samples_are_independent_and_quantiles_use_nearest_rank)
{
    purr_profile_report report = {0};
    const double values[] = {5, 0, 10, 2, 6, 1, 4, 3, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19};
    for (uint32_t i = 0; i < sizeof values / sizeof values[0]; i++) purr_profile_report_alongside(&report, values[i]);
    purr_profile_report_alongside(&report, -1);
    purr_profile_report_alongside(&report, NAN);
    purr_profile_report_alongside(&report, INFINITY);
    char *text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    const purr_json j = report_json(text), timing = field(j, "ticks_alongside");
    PURR_CHECK(number(field(timing, "samples")) == 20 && number(field(timing, "quantile_samples")) == 20);
    PURR_CHECK(number(field(timing, "total_ms")) == 190 && number(field(timing, "mean_ms")) == 9.5);
    PURR_CHECK(number(field(timing, "min_ms")) == 0 && number(field(timing, "max_ms")) == 19);
    PURR_CHECK(number(field(timing, "p50_ms")) == 9 && number(field(timing, "p95_ms")) == 18);
    PURR_CHECK(!boolean(field(timing, "quantiles_estimated")));
    PURR_CHECK(number(field(field(j, "frames"), "measured")) == 0);
    PURR_CHECK(null_value(field(field(j, "cpu_work"), "mean_ms")));
    free(text);
    purr_profile_report_free(&report);
}

PURR_TEST(profile_report_reservoir_is_bounded_and_preserves_full_totals)
{
    purr_profile_report report = {0}, again = {0};
    for (uint32_t i = 1; i <= PURR_PROFILE_REPORT_SAMPLES; i++) purr_profile_report_alongside(&report, (double)i);
    char *text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    purr_json timing = field(report_json(text), "ticks_alongside");
    PURR_CHECK(!boolean(field(timing, "quantiles_estimated")));
    PURR_CHECK(number(field(timing, "p50_ms")) == (double)PURR_PROFILE_REPORT_SAMPLES / 2.0);
    free(text);

    purr_profile_report_alongside(&report, (double)PURR_PROFILE_REPORT_SAMPLES + 1.0);
    const uint32_t total = PURR_PROFILE_REPORT_SAMPLES + 1u;
    for (uint32_t i = 1; i <= total; i++) purr_profile_report_alongside(&again, (double)i);
    text = written(&report, &(purr_profile_report_info){0});
    char *repeated = written(&again, &(purr_profile_report_info){0});
    PURR_REQUIRE(text && repeated);
    timing = field(report_json(text), "ticks_alongside");
    PURR_CHECK(boolean(field(timing, "quantiles_estimated")));
    PURR_CHECK(number(field(timing, "quantile_samples")) == PURR_PROFILE_REPORT_SAMPLES);
    PURR_CHECK(number(field(timing, "samples")) == total);
    PURR_CHECK(number(field(timing, "total_ms")) == (double)total * (double)(total + 1u) / 2.0);
    PURR_CHECK(number(field(timing, "mean_ms")) == (double)(total + 1u) / 2.0);
    PURR_CHECK(number(field(timing, "max_ms")) == total && number(field(timing, "min_ms")) == 1);
    PURR_CHECK(number(field(timing, "p50_ms")) <= number(field(timing, "p95_ms")));
    PURR_CHECK(strcmp(text, repeated) == 0);
    free(text);
    free(repeated);
    purr_profile_report_free(&report);
    purr_profile_report_free(&again);
}

PURR_TEST(profile_report_limits_drop_new_rows_without_aliasing_or_hiding_loss)
{
    purr_profile_report report = {0};
    purr_profile p = {0};
    purr_profile_report_begin(&report, &p, 1);
    purr_profile_count(&p.views, PURR_PROFILE_REPORT_ROWS + 1u);
    for (uint32_t i = 0; i <= PURR_PROFILE_REPORT_ROWS; i++) {
        char name[32];
        snprintf(name, sizeof name, "View%u", (unsigned)i);
        purr_profile_add(&p.views, i, name, 0, REPORT_MS);
    }
    purr_profile_report_end(&report, &p);
    char *text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    purr_json j = report_json(text);
    PURR_CHECK(array_count(field(j, "views")) == PURR_PROFILE_REPORT_ROWS);
    PURR_CHECK(number(field(field(j, "limits"), "dropped_timing_observations")) == 1);
    free(text);
    purr_profile_free(&p);
    purr_profile_report_free(&report);

    char *oversized = malloc(PURR_PROFILE_REPORT_SOURCE_BYTES + 1u);
    PURR_REQUIRE(oversized);
    memset(oversized, 'x', PURR_PROFILE_REPORT_SOURCE_BYTES);
    oversized[PURR_PROFILE_REPORT_SOURCE_BYTES] = '\0';
    purr_profile_report_begin(&report, &p, 1);
    purr_profile_count(&p.views, 1);
    purr_profile_add(&p.views, 0, oversized, 0, REPORT_MS);
    free(oversized);
    purr_profile_report_end(&report, &p);
    text = written(&report, &(purr_profile_report_info){0});
    PURR_REQUIRE(text);
    j = report_json(text);
    PURR_CHECK(array_count(field(j, "views")) == 0);
    PURR_CHECK(number(field(field(j, "limits"), "dropped_timing_observations")) == 1);
    free(text);
    purr_profile_free(&p);
    purr_profile_report_free(&report);
}
