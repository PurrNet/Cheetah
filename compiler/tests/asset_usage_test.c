#include "asset_files.h"
#include "asset_usage.h"
#include "codegen.h"
#include "folders.h"
#include "purr/pack.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void capture(void *user, const diag_severity severity, const loc at, const char *message)
{
    (void)at;
    if (severity == DIAG_ERROR) {
        *(bool *)user = true;
        fprintf(stderr, "%s\n", message);
    }
}

static program *checked(const char *text)
{
    diag_reset();
    lex_symbols_reset();
    bool errors = false;
    diag_set_sink(capture, &errors);
    source *src = NEW(source);
    *src = (source){.path = ASSET_USAGE_ROOT "/compiler/tests/e2e/asset_usage.purr", .text = text, .len = strlen(text)};
    diag_add_source(src);
    program *p = program_new();
    token *tokens = lex(src);
    const bool ok = tokens && parse_file(p, src, tokens, false) && check(p) && !errors;
    diag_set_sink(NULL, NULL);
    return ok ? p : NULL;
}

static void done(void)
{
    asset_files_forget();
    diag_reset();
    arena_reset();
    lex_symbols_reset();
}

PURR_TEST(transform_correction_defaults_preserve_explicit_two_dimensional_shard_positions)
{
    program *p = checked("settings { shards = true; reach = 1; } "
        "component Place { [Position] float2 position; } scene Main {} "
        "event(EarlySpawned) Start(with Main) { Spawn(Place, Transform); }");
    PURR_REQUIRE(p);
    PURR_CHECK(p->transform->fields.items[0].view_correction == 1);
    PURR_CHECK(p->transform->fields.items[1].view_correction == 2);
    PURR_CHECK(p->transform->fields.items[2].view_correction == 0);
    PURR_REQUIRE(p->positions.count == 1);
    PURR_CHECK(str_eq_c(p->positions.items[0].component->name, "Place"));
    done();
}

// Numbers and bools are said where they stand (asset_usage.c, literal): each part of one tells two games apart, and
// where in the file it is doesn't
PURR_TEST(simulation_identity_tracks_each_value_of_a_spawn_and_not_where_it_is_written)
{
#define SPAWNS(values) "component Body { float mass; int kind; long id; bool awake; float3 at; } scene Main {} " \
        "event(EarlySpawned) Start(with Main) { Spawn(Body { " values " }); }"
    static const char *const sources[] = {
        SPAWNS("mass = 1.5, kind = 2, id = 3L, awake = true, at = float3(1, 2, 3)"),
        SPAWNS("\n\n  mass = 1.5,\n  kind = 2, id = 3L,\n awake = true, at = float3(1, 2,\n 3)"),
        SPAWNS("mass = 1.25, kind = 2, id = 3L, awake = true, at = float3(1, 2, 3)"),
        SPAWNS("mass = -1.5, kind = 2, id = 3L, awake = true, at = float3(1, 2, 3)"),
        SPAWNS("mass = 1.5, kind = 3, id = 3L, awake = true, at = float3(1, 2, 3)"),
        SPAWNS("mass = 1.5, kind = 2, id = 4294967299L, awake = true, at = float3(1, 2, 3)"),
        SPAWNS("mass = 1.5, kind = 2, id = 3L, awake = false, at = float3(1, 2, 3)"),
        SPAWNS("mass = 1.5, kind = 2, id = 3L, awake = true, at = float3(2, 1, 3)"),
        SPAWNS("kind = 2, id = 3L, awake = true, at = float3(1, 2, 3)"),
    };
#undef SPAWNS
    enum { SOURCES = sizeof sources / sizeof *sources };
    uint8_t ids[SOURCES][32];
    for (int i = 0; i < SOURCES; i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p);
        program_simulation_id(p, ids[i], false);
        for (int k = 0; k < i; k++) PURR_CHECK((memcmp(ids[k], ids[i], 32) == 0) == (k == 0 && i == 1));
        done();
    }
}

PURR_TEST(simulation_identity_tracks_match_helpers_but_not_view_helpers_or_local_defaults)
{
    static const char *const sources[] = {
        "singleton State { float value; local float color = 1; } scene Main {} "
        "float Step() { return 1; } float Shade() { return 1; } "
        "system Tick(mut State s) { s.value += Step(); } view Show(mut State s) { s.color = Shade(); }",
        "singleton State { float value; local float color = 2; } scene Main {} "
        "float Step() { return 1; } float Shade() { return 2; } "
        "system Tick(mut State s) { s.value += Step(); } view Show(mut State s) { s.color = Shade() + 1; }",
        "singleton State { float value; local float color = 2; } scene Main {} "
        "float Step() { return 2; } float Shade() { return 2; } "
        "system Tick(mut State s) { s.value += Step(); } view Show(mut State s) { s.color = Shade() + 1; }",
        "singleton State { float value; local float color = 2; } scene Main {} "
        "float Step() { return 1; } float Shade() { return 2; } "
        "system Tick(mut State s) { s.value -= Step(); } view Show(mut State s) { s.color = Shade() + 1; }"
    };
    uint8_t first[32];
    for (int i = 0; i < 4; i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p);
        uint8_t id[32]; program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else PURR_CHECK((memcmp(first, id, sizeof first) == 0) == (i == 1));
        done();
    }
}

PURR_TEST(simulation_identity_ignores_local_singleton_positions_and_attached_fields)
{
    static const char *const sources[] = {
        "singleton Dice { Random random; } singleton Later { Random random; } scene Main {} "
        "local singleton Paint { int color; } "
        "system Roll(mut Dice dice, mut Later later) { _ = dice.random.NextInt(1000); _ = later.random.NextInt(1000); }",
        "local singleton Paint { int color; } "
        "singleton Dice { Random random; } singleton Later { Random random; } scene Main {} "
        "system Roll(mut Dice dice, mut Later later) { _ = dice.random.NextInt(1000); _ = later.random.NextInt(1000); }",
        "singleton Dice { Random random; local float color; } singleton Later { Random random; } scene Main {} "
        "local singleton Paint { int color; } "
        "system Roll(mut Dice dice, mut Later later) { _ = dice.random.NextInt(1000); _ = later.random.NextInt(1000); }"
    };
    uint8_t first[32];
    for (int i = 0; i < 3; i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p);
        uint8_t id[32];
        program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else {
            if (memcmp(first, id, sizeof first) != 0) printf("    local singleton variant %d differs\n", i);
            PURR_CHECK(memcmp(first, id, sizeof first) == 0);
        }
        done();
    }
}

PURR_TEST(simulation_identity_ignores_discard_storage_source_locations)
{
    static const char *const sources[] = {
        "bool Store(out int value) { value = 1; return true; } scene Main {} system Tick() { _ = Store(out _); }",
        "\n\nbool Store(out int value) { value = 1; return true; }\nscene Main {}\nsystem Tick() {\n    _ = Store(out _);\n}",
        "bool Store(out int value) { value = 2; return true; } scene Main {} system Tick() { _ = Store(out _); }"
    };
    uint8_t first[32];
    for (int i = 0; i < 3; i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p);
        uint8_t id[32];
        program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else PURR_CHECK((memcmp(first, id, sizeof first) == 0) == (i == 1));
        done();
    }
}

// Whether players hear each other early is one game's or another's: a Consensus room's players all do, or none. Said as it is
// anyway, or in a game that predicts nobody else, it changes nothing
PURR_TEST(simulation_identity_tracks_early_inputs_where_they_are_used)
{
    static const struct { const char *settings; int same; } cases[] = {
        {"", 0}, {"earlyInputs = true;", 0}, {"earlyInputs = false;", 2},
        {"prediction = Prediction.Delay;", 3}, {"prediction = Prediction.Delay; earlyInputs = false;", 3},
    };
    uint8_t ids[5][32];
    for (int i = 0; i < 5; i++) {
        char text[256];
        snprintf(text, sizeof text, "settings { %s } input Controls { float2 move; } scene Main {} system Tick() { }", cases[i].settings);
        program *p = checked(text);
        PURR_REQUIRE(p);
        PURR_CHECK(p->late_inputs == (cases[i].same != 0));
        program_simulation_id(p, ids[i], false);
        for (int k = 0; k < i; k++) PURR_CHECK((memcmp(ids[k], ids[i], sizeof ids[i]) == 0) == (cases[k].same == cases[i].same));
        done();
    }
}

// Which things a client predicts is its own business: two builds that differ only in their filters play together. In plain
// Rollback a kind that no filter could leave out before has a mark more in its world, and that's another one
PURR_TEST(simulation_identity_ignores_what_a_filter_says)
{
    static const char *const settings[] = {"", "settings { predictionRange = 30; }", "settings { prediction = Prediction.Owned; }"};
    static const char *const filters[] = {"", "predict Aims(Enemy enemy, PlayerID player) { return enemy.target == player; }",
        "predict Near(Enemy enemy, PlayerID player) { return enemy.at.x < 5; }\npredict Held(Enemy enemy, PlayerID player) { return enemy.held; }"};
    for (int i = 0; i < 3; i++) {
        uint8_t ids[3][32];
        for (int k = 0; k < 3; k++) {
            char text[1024];
            snprintf(text, sizeof text, "%s\nscene Main { }\ncomponent Enemy { [Position] float2 at; PlayerID target; bool held; }\n"
                     "event(PlayerJoined joined) Join() { Spawn(Enemy { target = joined.player }); }\n"
                     "system Walk(mut Enemy enemy, Time time) { enemy.at.x += time.dt; }\n%s\n", settings[i], filters[k]);
            const program *p = checked(text);
            PURR_REQUIRE(p != NULL);
            program_simulation_id(p, ids[k], false);
        }
        PURR_CHECK(memcmp(ids[1], ids[2], sizeof ids[1]) == 0);
        PURR_CHECK((memcmp(ids[0], ids[1], sizeof ids[0]) == 0) == (i != 0));
    }
    done();
}

PURR_TEST(simulation_identity_preserves_recipient_listener_wire_contract)
{
    static const char prefix[] =
        "component Marker { int value; local int color = 1; } component Gate { int value; } "
        "singleton State { int value; } local singleton Fx { int count; } "
        "local singleton OtherFx { float count; } scene Main {} "
        "event(EarlySpawned) Setup(with Main) { Spawn(Marker, Gate, Visibility); } ";
    static const char *const listeners[] = {
        "int Shade() { return 1; } local event(EarlySpawned) Show(Marker m, mut Fx fx) { fx.count += m.value + Shade(); }",
        "int Shade() { return 99; } local event(EarlySpawned) Show(Marker m, mut Fx fx) { fx.count += m.value * 2 + Shade(); }",
        "int Shade() { return 1; } local event(EarlySpawned) Show(Marker m, mut OtherFx fx) { fx.count += m.value + Shade(); }",
        "int Shade() { return 1; } local event(EarlySpawned) Show(mut Marker m, mut Fx fx) { m.color += 1; fx.count += m.value + Shade(); }",
        "local event(EarlySpawned) Show(Marker m, mut Fx fx) { fx.count += m.value; } "
            "local event(EarlySpawned) Extra(Marker m, mut Fx fx) { fx.count += m.value; }",
        "local event(EarlySpawned) Show(Marker m, mut Fx fx, with Gate) { fx.count += m.value; }",
        "local event(EarlySpawned) Show(Marker m, mut Fx fx, without Gate) { fx.count += m.value; }",
        "local event(verified EarlySpawned) Show(Marker m, mut Fx fx) { fx.count += m.value; }",
        "local event(EarlySpawned) Show(State state, mut Fx fx, with Marker) { fx.count += state.value; }",
        "local event(EarlySpawned) Show(Marker m, mut Fx fx, query (Marker other) rows) "
            "{ fx.count += m.value; foreach (var row in rows) fx.count += row.other.value; }",
        "local event(EarlySpawned) Show(Marker m, mut Fx fx, query (Marker other, without Gate) rows) "
            "{ fx.count += m.value; foreach (var row in rows) fx.count += row.other.value; }",
        "local event(EarlySpawned) Show(Marker m, mut Fx fx, query (with Marker, Gate gate) rows) "
            "{ fx.count += m.value; foreach (var row in rows) fx.count += row.gate.value; }"
    };
    uint8_t first[32], with_filter[32], query[32];
    for (int i = 0; i < (int)(sizeof listeners / sizeof listeners[0]); i++) {
        char source[4096];
        snprintf(source, sizeof source, "%s%s", prefix, listeners[i]);
        program *p = checked(source);
        PURR_REQUIRE(p && p->visibility_state);
        uint8_t id[32];
        program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else PURR_CHECK((memcmp(first, id, sizeof first) == 0) == (i == 1 || i == 2 || i == 3));
        if (i == 5) memcpy(with_filter, id, sizeof with_filter);
        if (i == 6) PURR_CHECK(memcmp(with_filter, id, sizeof with_filter) != 0);
        if (i == 9) memcpy(query, id, sizeof query);
        if (i > 9) PURR_CHECK(memcmp(query, id, sizeof query) != 0);
        done();
    }
}

PURR_TEST(simulation_identity_includes_effective_sparse_wire_storage_from_unused_helpers)
{
    static const char prefix[] =
        "component Marker { int value; } component Unused { List<int> values; } "
        "component Other { long value; } scene Main {} "
        "event(EarlySpawned) Setup(with Main) { Spawn(Marker, Unused, Other, Visibility); } ";
    static const char *const helpers[] = {
        "void NeverCalled(mut Visibility v) { v.Set<Unused>(Audience.None); }",
        "",
        "void NeverCalled(mut Visibility v) { v.Set<Other>(Audience.None); }",
        "void NeverCalled(mut Visibility v) { v.Reset<Unused>(); }"
    };
    uint8_t first[32], dense[32];
    for (int i = 0; i < 4; i++) {
        char source[4096];
        snprintf(source, sizeof source, "%s%s", prefix, helpers[i]);
        program *p = checked(source);
        PURR_REQUIRE(p && p->visibility_state);
        uint8_t id[32];
        program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else PURR_CHECK((memcmp(first, id, sizeof first) == 0) == (i == 3));
        if (i == 1) memcpy(dense, id, sizeof dense);
        if (i == 2) PURR_CHECK(memcmp(dense, id, sizeof dense) != 0);
        done();
    }
}

PURR_TEST(simulation_identity_preserves_global_listener_query_record_order)
{
    static const char prefix[] =
        "component Marker { int value; } component Gate { int value; } "
        "local singleton Fx { int count; } scene Main {} "
        "event(EarlySpawned) Setup(with Main) { Spawn(Marker, Gate, Visibility); } ";
    static const char appeared[] =
        "local event(EarlySpawned) Show(mut Fx fx, query (Marker marker) rows) "
        "{ foreach (var row in rows) fx.count += row.marker.value; } ";
    static const char destroyed[] =
        "local event(Destroyed) Hide(mut Fx fx, query (Gate gate) rows) "
        "{ foreach (var row in rows) fx.count += row.gate.value; } ";
    uint8_t first[32];
    for (int reversed = 0; reversed < 2; reversed++) {
        char source[4096];
        snprintf(source, sizeof source, "%s%s%s", prefix, reversed ? destroyed : appeared, reversed ? appeared : destroyed);
        program *p = checked(source);
        PURR_REQUIRE(p && p->visibility_state);
        uint8_t id[32];
        program_simulation_id(p, id, false);
        if (!reversed) memcpy(first, id, sizeof first);
        else PURR_CHECK(memcmp(first, id, sizeof first) != 0);
        done();
    }
}

PURR_TEST(simulation_identity_keeps_local_only_listeners_outside_nonvisibility_wire)
{
    static const char *const sources[] = {
        "component Marker { int value; } component Gate { int value; } local singleton Fx { int count; } scene Main {} "
        "event(EarlySpawned) Setup(with Main) { Spawn(Marker, Gate); } "
        "local event(EarlySpawned) Show(Marker marker, mut Fx fx) { fx.count += marker.value; }",
        "component Marker { int value; } component Gate { int value; } local singleton Fx { int count; } scene Main {} "
        "event(EarlySpawned) Setup(with Main) { Spawn(Marker, Gate); } "
        "local event(verified EarlySpawned) Show(Marker marker, mut Fx fx, without Gate) { fx.count += marker.value * 2; }"
    };
    uint8_t first[32];
    for (int i = 0; i < 2; i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p && !p->visibility_state);
        uint8_t id[32];
        program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else PURR_CHECK(memcmp(first, id, sizeof first) == 0);
        done();
    }
}

// A split world's regions tell each other of the events that local handlers hear, in messages every machine predicts: a
// build whose local code hears one more tells more. In a match of one world nothing of that is there
PURR_TEST(simulation_identity_tells_which_events_a_split_worlds_regions_tell_each_other_of)
{
    static const char *const settings[] = {"settings { shards = true; reach = 1; } ", ""};
    static const char *const ears[] = {"", "local event(Died died) Show(mut Fx fx) { fx.count += 1; }",
                                       "[Embed] local event(Died heard) PurrEmbed_Died() { }"};
    for (int split = 0; split < 2; split++) {
        uint8_t ids[3][32];
        for (int i = 0; i < 3; i++) {
            char text[1024];
            snprintf(text, sizeof text, "%scomponent Boss { [Position] float2 at; int hp; } event Died { int score; } "
                     "local singleton Fx { int count; } scene Main {} event(EarlySpawned) Setup(with Main) { Spawn(Boss { hp = 2 }); } "
                     "system Fight(mut Boss boss) { boss.hp -= 1; if (boss.hp == 0) Send(Died { score = 1 }); } %s", settings[split], ears[i]);
            program *p = checked(text);
            PURR_REQUIRE(p);
            program_simulation_id(p, ids[i], false);
            done();
        }
        PURR_CHECK((memcmp(ids[0], ids[1], 32) != 0) == (split == 0));
        PURR_CHECK(memcmp(ids[1], ids[2], 32) == 0 && "whoever hears it");
    }
}

PURR_TEST(simulation_identity_preserves_ordered_edges_to_shared_expressions)
{
    static const char *const sources[] = {
        "const int A = 1; const int B = 2; singleton State { int value; } scene Main {} system Tick(mut State s) { s.value = A - B; }",
        "const int A = 1; const int B = 2; singleton State { int value; } scene Main {} system Tick(mut State s) { s.value = B - A; }"
    };
    uint8_t first[32];
    for (int i = 0; i < 2; i++) {
        program *p = checked(sources[i]); PURR_REQUIRE(p);
        uint8_t id[32]; program_simulation_id(p, id, false);
        if (!i) memcpy(first, id, sizeof first);
        else PURR_CHECK(memcmp(first, id, sizeof first) != 0);
        done();
    }
}

PURR_TEST(simulation_identity_includes_simulation_asset_content_and_excludes_view_only_assets)
{
    program *p = checked("asset string kept = \"assets/rules.txt\"; asset string visual = \"assets/rules.txt\"; "
        "scene Main {} singleton State { int size; } system Tick(mut State s) { s.size = kept.length; } "
        "view Show() { Debug.Log(visual); }");
    PURR_REQUIRE(p && p->assets.count == 2);
    uint8_t before[32], after[32];
    program_simulation_id(p, before, false);
    // Each declaration can share cached source bytes. Supply a distinct edited
    // value rather than mutating the cache shared by these two declarations.
    uint8_t conservative[32];
    program_simulation_id(p, conservative, true);
    asset_value changed = *p->assets.items[1]->asset;
    asset_match item = changed.items[0]; item.hash[0] ^= 1u; changed.items = &item;
    p->assets.items[1]->asset = &changed;
    program_simulation_id(p, after, false);
    PURR_CHECK(memcmp(before, after, 32) == 0);
    program_simulation_id(p, after, true);
    PURR_CHECK(memcmp(conservative, after, 32) != 0);
    p->assets.items[0]->asset = &changed;
    program_simulation_id(p, after, false);
    PURR_CHECK(memcmp(before, after, 32) != 0);
    done();
    p = checked("asset string unused = \"assets/rules.txt\"; scene Main {}");
    PURR_REQUIRE(p);
    PURR_CHECK(!program_simulation_id(p, before, false));
    PURR_CHECK(program_simulation_id(p, after, true));
    done();
}

// The walk of a big program goes through its buffer many times. Each of its numbers still counts: one near the start,
// in the middle and at the end, and one that takes more bytes than the one it was, and the same program says the same
PURR_TEST(simulation_parts_have_every_number_of_a_long_walk)
{
    enum { LINES = 256 };
    static const struct { int line, value; } changes[] = {{-1, 0}, {-1, 0}, {0, 1}, {1, 500}, {128, 129}, {255, 254}, {255, 70000}};
    enum { CHANGES = sizeof changes / sizeof *changes };
    uint8_t id[CHANGES][32], code[CHANGES][32], assets[CHANGES][32];
    for (int k = 0; k < CHANGES; k++) {
        sb source = {0};
        sb_put(&source, "scene Main {} singleton State { int count; } system Tick(mut State s) {");
        for (int i = 0; i < LINES; i++) sb_printf(&source, "s.count += %d;", changes[k].line == i ? changes[k].value : i);
        sb_put(&source, "}");
        program *p = checked(source.data);
        PURR_REQUIRE(p);
        uint8_t plain[32];
        PURR_CHECK(!program_simulation_digests(p, id[k], false, code[k], assets[k]));
        PURR_CHECK(!program_simulation_id(p, plain, false));
        PURR_CHECK(memcmp(id[k], plain, 32) == 0);
        done();
        PURR_CHECK(memcmp(assets[k], assets[0], 32) == 0); // It has none
        for (int before = 0; before < k; before++) {
            const bool same = k == 1; // The one with nothing changed, again
            PURR_CHECK((memcmp(id[k], id[before], 32) == 0) == same && (memcmp(code[k], code[before], 32) == 0) == same);
        }
    }
}

// What a refused join names (purr/simulation_parts.h): an asset's content in its own part, the rest of the code in
// another, and the identity what it was without them
PURR_TEST(simulation_parts_tell_an_assets_content_from_the_rest_of_the_code)
{
    static const char *const sources[] = {
        "asset string kept = \"assets/rules.txt\"; scene Main {} singleton State { int size; } "
        "system Tick(mut State s) { s.size = kept.length; }",
        "asset string kept = \"assets/rules.txt\"; scene Main {} singleton State { int size; } "
        "system Tick(mut State s) { s.size = kept.length + 1; }",
    };
    program *p = checked(sources[0]);
    PURR_REQUIRE(p && p->assets.count == 1);
    uint8_t id[32], plain[32], code[32], assets[32], id2[32], code2[32], assets2[32];
    program_simulation_digests(p, id, false, code, assets);
    program_simulation_id(p, plain, false);
    PURR_CHECK(memcmp(id, plain, 32) == 0);
    // The file's bytes another: the identity and the assets' part differ, the code's doesn't
    asset_value changed = *p->assets.items[0]->asset;
    asset_match item = changed.items[0];
    item.hash[0] ^= 1u;
    changed.items = &item;
    p->assets.items[0]->asset = &changed;
    program_simulation_digests(p, id2, false, code2, assets2);
    PURR_CHECK(memcmp(id, id2, 32) != 0 && memcmp(code, code2, 32) == 0 && memcmp(assets, assets2, 32) != 0);
    done();
    // The code another, the file the same: the code's part differs, the assets' doesn't
    p = checked(sources[1]);
    PURR_REQUIRE(p);
    program_simulation_digests(p, id2, false, code2, assets2);
    PURR_CHECK(memcmp(id, id2, 32) != 0 && memcmp(code, code2, 32) != 0 && memcmp(assets, assets2, 32) == 0);
    done();
}

static bool has_asset(const program *p, const char *name)
{
    for (int i = 0; i < p->assets.count; i++) if (str_eq_c(p->assets.items[i]->name, name)) return true;
    return false;
}

static void *read_bytes(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
    const long length = ftell(f);
    if (length < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    char *bytes = calloc((size_t)length + 1, 1);
    if (!bytes) { fclose(f); return NULL; }
    *size = fread(bytes, 1, (size_t)length, f);
    fclose(f);
    if (*size != (size_t)length) { free(bytes); return NULL; }
    return bytes;
}

static void free_info(game_info *info)
{
    for (int i = 0; i < info->asset_count; i++) free(info->asset_paths[i]);
    free(info->asset_paths);
}

PURR_TEST(asset_usage_server_follows_simulation_helpers_and_preserves_client_identity)
{
    static const char text[] =
        "asset string keep = \"assets/rules.txt\";\n"
        "asset string visual = \"assets/rules.txt\";\n"
        "asset Grid2<Color> picture = \"assets/hero.png\";\n"
        "asset AnimationCatalog clips = \"animations/clips/a.gltf\";\n"
        "component Art { int2 extent = picture.size; }\n"
        "int Rules() { return keep.length; }\n"
        "int Visual() { return visual.length; }\n"
        "singleton State { int value; }\nscene Main { }\nsystem Tick(mut State state) { state.value = Rules(); }\n"
        "view Show() { local Spawn(Art { }); Debug.Assert(Visual() > 0 && clips.count > 0 && picture.size.x > 0); }\n";
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    char *client_header = NULL;
    size_t client_size = 0;
    for (int server = 0; server < 2; server++) {
        program *p = checked(text);
        PURR_REQUIRE(p);
        const codegen_options options = {.name = "server_usage", .out_dir = ASSET_USAGE_WORK,
            .pack = ASSET_USAGE_WORK "/server_usage.pack", .server = server != 0, .strip_server_assets = server != 0};
        PURR_REQUIRE(codegen(p, &options));
        size_t size;
        char *h = read_bytes(ASSET_USAGE_WORK "/server_usage.h", &size);
        PURR_REQUIRE(h);
        if (!server) { client_header = h; client_size = size; }
        else {
            PURR_CHECK(size > client_size && memcmp(client_header, h, client_size) == 0);
            PURR_CHECK(p->assets.count == 1 && has_asset(p, "keep"));
            free(h);
        }
        purr_pack_header *pack = read_bytes(options.pack, &size);
        PURR_REQUIRE(pack);
        PURR_CHECK(pack->entries == (server ? 1u : 4u));
        free(pack);
        done();
    }
    free(client_header);
}

PURR_TEST(asset_usage_server_retains_dynamic_match_asset_reference_targets)
{
    static const char text[] =
        "asset string defaults = \"assets/rules.txt\";\n"
        "struct V { float3 position; int extra = defaults.length; }\n"
        "asset Mesh<V> first = \"assets/meshes/quad.glb\";\n"
        "asset Mesh<V> second = \"assets/meshes/quad.glb\";\n"
        "asset List<Mesh<V>> choices = \"assets/meshes/*.glb\";\n"
        "asset Map<string, Mesh<V>> catalog = \"assets/meshes/*.glb\";\n"
        "asset Grid2<Color> picture = \"assets/hero.png\";\n"
        "input Controls { Asset<Mesh<V>> choice; }\n"
        "singleton State { int count; }\nscene Main { }\n"
        "system Use(Controls input, mut State state) { state.count = input.choice.Value.vertices.count; }\n";
    program *p = checked(text);
    PURR_REQUIRE(p);
    program_strip_server_assets(p);
    PURR_CHECK(has_asset(p, "first") && has_asset(p, "second") && has_asset(p, "defaults"));
    PURR_CHECK(has_asset(p, "choices") && has_asset(p, "catalog"));
    PURR_CHECK(!has_asset(p, "picture"));
    done();
}

PURR_TEST(asset_usage_server_retains_dynamic_skinned_asset_reference_targets)
{
    static const char text[] =
        "asset string defaults = \"assets/rules.txt\";\n"
        "struct V { float3 position; int extra = defaults.length; }\n"
        "using Model = SkinnedMesh<V>;\nusing Reference = Asset<Model>;\n"
        "asset Model first = \"skinned/models/a.gltf\";\n"
        "asset Model second = \"skinned/rest.gltf\";\n"
        "asset Mesh<V> staticModel = \"assets/meshes/quad.glb\";\n"
        "asset Grid2<Color> picture = \"assets/hero.png\";\n"
        "input Controls { Reference choice; }\n"
        "singleton State { int count; }\nscene Main;\n"
        "system Use(Controls input, mut State state) { state.count = input.choice.Value.vertices.count; }\n";
    program *p = checked(text);
    PURR_REQUIRE(p);
    program_strip_server_assets(p);
    PURR_CHECK(has_asset(p, "first") && has_asset(p, "second") && has_asset(p, "defaults"));
    PURR_CHECK(!has_asset(p, "picture") && !has_asset(p, "staticModel"));
    done();
}

PURR_TEST(server_pack_follows_the_read_column_of_each_data_row)
{
    program *p = checked(
        "asset string first = \"assets/rules.txt\"; asset string second = \"assets/rules.txt\";\n"
        "asset string visual = \"assets/rules.txt\";\n"
        "data Rule { string value; string label; }\n"
        "data Rule A { value = first, label = visual } data Rule B { value = second }\n"
        "singleton State { Rule choice; int count; } scene Main {}\n"
        "system Tick(mut State s) { s.count += s.choice.value.length; }\n"
        "view Draw(State s) { Debug.Log(s.choice.label); }\n");
    PURR_REQUIRE(p);
    program_strip_server_assets(p);
    PURR_CHECK(has_asset(p, "first") && has_asset(p, "second"));
    PURR_CHECK(!has_asset(p, "visual"));
    done();
}

PURR_TEST(asset_usage_retains_instantiated_prefab_values)
{
    static const char text[] =
        "asset string kept = \"assets/rules.txt\";\n"
        "asset string unused = \"assets/rules.txt\";\n"
        "component Label { string text; }\n"
        "prefab Child { Label { text = kept }; }\n"
        "prefab Tree { entity Child : Child { } }\n"
        "prefab Unused { Label { text = unused }; }\n"
        "scene Main { }\nevent(EarlySpawned) Setup(with Main) { Spawn(Tree); }\n";
    program *p = checked(text);
    PURR_REQUIRE(p);
    program_strip_unused_assets(p);
    PURR_CHECK(has_asset(p, "kept"));
    PURR_CHECK(!has_asset(p, "unused"));
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    const codegen_options options = {.name = "prefab_usage", .out_dir = ASSET_USAGE_WORK,
        .pack = ASSET_USAGE_WORK "/prefab_usage.pack", .strip_unused_assets = true};
    PURR_REQUIRE(codegen(p, &options));
    size_t size;
    purr_pack_header *pack = read_bytes(options.pack, &size);
    PURR_REQUIRE(pack && size >= sizeof *pack);
    PURR_CHECK(pack->entries == 1);
    free(pack);
    done();
}

PURR_TEST(asset_usage_retains_checked_defaults_helpers_operators_views_and_collections)
{
    static const char text[] =
        "asset string unused = \"assets/rules.txt\";\n"
        "asset string direct = \"assets/rules.txt\";\n"
        "asset string helper = \"assets/rules.txt\";\n"
        "asset string nested = \"assets/rules.txt\";\n"
        "asset string operated = \"assets/rules.txt\";\n"
        "asset string vertexDefault = \"assets/rules.txt\";\n"
        "asset Grid2<Color> image = \"assets/hero.png\";\n"
        "asset List<byte> viewBytes = \"assets/table.bin\";\n"
        "asset List<string> list = \"assets/notes/*.txt\";\n"
        "asset Map<string, string> map = \"assets/notes/*.txt\";\n"
        "struct Nested { string text = nested; }\n"
        "const Nested NESTED = default;\n"
        "int Uncalled(int value = default) { return helper.length + value; }\n"
        "struct Count { int value; int operator +(Count a, int b) { return operated.length + a.value + b; } }\n"
        "struct Corner { float3 position; int extra = vertexDefault.length; }\n"
        "asset Mesh<Corner> mesh = \"assets/meshes/quad.glb\";\n"
        "asset SkinnedMesh<Corner> skin = \"skinned/models/a.gltf\";\n"
        "asset AnimationCatalog unusedClips = \"animations/clips/a.gltf\";\n"
        "singleton State { int count = direct.length; string text = NESTED.text; }\n"
        "system Tick(mut State state) { state.count = list.count + map.count + mesh.vertices.count + skin.vertices.count + (Count { } + 1); }\n"
        "local singleton Seen { Color color; }\n"
        "Color CellAt(int2 at) { return image[at.x, at.y]; }\n"
        "view Show(mut Seen seen) { seen.color = CellAt(int2(0, 0)) * float(viewBytes.count); }\n"
        "scene Main { }\n";
    program *p = checked(text);
    PURR_REQUIRE(p);
    PURR_CHECK(p->assets.count == 13);
    program_strip_unused_assets(p);
    PURR_CHECK(p->assets.count == 11);
    PURR_CHECK(!has_asset(p, "unused") && !has_asset(p, "unusedClips"));
    static const char *const names[] = {"direct", "helper", "nested", "operated", "vertexDefault", "image",
        "viewBytes", "list", "map", "mesh", "skin"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) PURR_CHECK(has_asset(p, names[i]));
    // Compaction must not change collection/declaration ordering or mutate
    // name-binding declarations used by checked expressions.
    PURR_CHECK(str_eq_c(p->assets.items[0]->name, "direct"));
    PURR_CHECK(str_eq_c(p->assets.items[p->assets.count - 1]->name, "skin"));
    PURR_CHECK(p->decls.count > p->assets.count);
    program_strip_unused_assets(p);
    PURR_CHECK(p->assets.count == 11);
    done();
}

PURR_TEST(asset_usage_codegen_opt_in_prunes_pack_globals_watch_paths_and_model_identity)
{
    static const char text[] =
        "asset string kept = \"assets/rules.txt\";\n"
        "asset List<byte> unused = \"assets/table.bin\";\n"
        "asset AnimationCatalog unusedClips = \"animations/clips/a.gltf\";\n"
        "singleton State { int count = kept.length; }\nscene Main { }\n";
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    for (int strip = 0; strip < 2; strip++) {
        program *p = checked(text);
        PURR_REQUIRE(p);
        game_info info = {0};
        const codegen_options options = {.name = "usage", .out_dir = ASSET_USAGE_WORK,
            .pack = ASSET_USAGE_WORK "/usage.pack", .strip_unused_assets = strip != 0, .info = &info};
        PURR_REQUIRE(codegen(p, &options));
        size_t size;
        purr_pack_header *pack = read_bytes(options.pack, &size);
        PURR_REQUIRE(pack && size >= sizeof *pack);
        PURR_CHECK(pack->entries == (strip ? 1u : 3u));
        free(pack);
        char *c = read_bytes(ASSET_USAGE_WORK "/usage.c", &size);
        PURR_REQUIRE(c);
        PURR_CHECK(strstr(c, "purr_asset_kept") != NULL);
        PURR_CHECK((strstr(c, "purr_asset_unused __attribute__((unused));") != NULL) == !strip);
        PURR_CHECK((strstr(c, "purr_asset_unusedClips") != NULL) == !strip);
        free(c);
        char *h = read_bytes(ASSET_USAGE_WORK "/usage.h", &size);
        PURR_REQUIRE(h);
        PURR_CHECK((strstr(h, "PURR_HAS_ASSETS") != NULL));
        PURR_CHECK((strstr(h, "unusedClips") != NULL) == !strip);
        free(h);
        PURR_CHECK(info.assets_affect_match); // The retained ordinary asset initializes match state too.
        PURR_CHECK(info.asset_count == (strip ? 1 : 3));
        for (int i = 0; strip && i < info.asset_count; i++) PURR_CHECK(strstr(info.asset_paths[i], "rules.txt") != NULL);
        free_info(&info);
        done();
    }
}

PURR_TEST(asset_usage_pruning_does_not_skip_unused_asset_validation)
{
    program *p = checked("asset Grid2<Color> unused = \"assets/bad.png\";\nscene Main { }\n");
    PURR_CHECK(!p);
    PURR_CHECK(diag_error_count() > 0);
    done();
}

PURR_TEST(asset_usage_runtime_decode_and_implicit_default_helpers_retain_assets)
{
    static const char text[] =
        "asset string dependency = \"assets/rules.txt\";\n"
        "asset List<byte> modelBytes = \"skinned/models/a.gltf\";\n"
        "asset string unused = \"assets/rules.txt\";\n"
        "struct Value { int count = dependency.length; }\n"
        "int Read(Value value = default) { return value.count; }\n"
        "struct Measure { int extra; int operator +(Measure value, int amount) { return Read() + value.extra + amount; } }\n"
        "struct Corner { float3 position; int extra = Measure { } + 1; }\n"
        "singleton Saved { SkinnedMesh<Corner> model; }\n"
        "system Tick(mut Saved saved) { saved.model = SkinnedMesh<Corner>.Decode(modelBytes)!; }\n"
        "int Missing() { Map<int, Value> values = default; mut Value result = Value { count = 0 }; values.TryGet(0, out result); return result.count; }\n"
        "scene Main { }\n";
    program *p = checked(text);
    PURR_REQUIRE(p);
    const codegen_options options = {.name = "decode", .out_dir = ASSET_USAGE_WORK,
        .pack = ASSET_USAGE_WORK "/decode.pack", .strip_unused_assets = true};
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    PURR_REQUIRE(codegen(p, &options));
    PURR_CHECK(p->assets.count == 2);
    PURR_CHECK(has_asset(p, "dependency") && has_asset(p, "modelBytes") && !has_asset(p, "unused"));
    size_t size;
    char *c = read_bytes(ASSET_USAGE_WORK "/decode.c", &size);
    PURR_REQUIRE(c);
    PURR_CHECK(strstr(c, "purr_asset_dependency") != NULL);
    PURR_CHECK(strstr(c, "purr_asset_modelBytes") != NULL);
    free(c);
    done();
}

PURR_TEST(asset_usage_all_unused_removes_an_old_pack_and_asset_api)
{
    static const char text[] = "asset List<byte> unused = \"assets/table.bin\";\nscene Main { }\n";
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    for (int strip = 0; strip < 2; strip++) {
        program *p = checked(text);
        PURR_REQUIRE(p);
        game_info info = {0};
        const codegen_options options = {.name = "empty", .out_dir = ASSET_USAGE_WORK,
            .pack = ASSET_USAGE_WORK "/empty.pack", .strip_unused_assets = strip != 0, .info = &info};
        PURR_REQUIRE(codegen(p, &options));
        unsigned long long size, modified;
        PURR_CHECK(folder_file_info(options.pack, &size, &modified) == !strip);
        size_t length;
        char *h = read_bytes(ASSET_USAGE_WORK "/empty.h", &length);
        PURR_REQUIRE(h);
        PURR_CHECK((strstr(h, "PURR_HAS_ASSETS") != NULL) == !strip);
        PURR_CHECK((strstr(h, "purr_assets_load") != NULL) == !strip);
        free(h);
        PURR_CHECK(info.asset_count == (strip ? 0 : 1));
        PURR_CHECK(!info.assets_affect_match);
        free_info(&info);
        done();
    }
}

PURR_TEST(release_diagnostic_names_preserve_identity_and_keep_the_map_private)
{
    static const char text[] =
        "asset string SecretAsset_319a = \"assets/rules.txt\";\n"
        "singleton State { int value; } scene Main {}\n"
        "system SecretSimulation_47db(mut State s) { s.value += SecretAsset_319a.length;\nDebug.Assert(s.value >= 0);\n}\n"
        "view SecretPresentation_8fa2(State s) { Debug.Assert(s.value >= 0, \"keep authored messages\"); }\n";
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    char *first_header = NULL;
    void *first_pack = NULL;
    size_t first_pack_size = 0;
    for (int stripped = 0; stripped < 3; stripped++) {
        program *p = checked(text);
        PURR_REQUIRE(p);
        const codegen_options options = {.name = "private_names", .out_dir = ASSET_USAGE_WORK,
            .pack = ASSET_USAGE_WORK "/private_names.pack", .strip_names = stripped == 1};
        PURR_REQUIRE(codegen(p, &options));
        size_t size;
        char *header = read_bytes(ASSET_USAGE_WORK "/private_names.h", &size);
        char *c = read_bytes(ASSET_USAGE_WORK "/private_names.c", &size);
        PURR_REQUIRE(header && c);
        if (!stripped) first_header = header;
        else { PURR_CHECK(strcmp(header, first_header) == 0); free(header); }
        PURR_CHECK((strstr(c, "\"SecretSimulation_47db\"") != NULL) == (stripped != 1));
        PURR_CHECK((strstr(c, "\"SecretPresentation_8fa2\"") != NULL) == (stripped != 1));
        if (stripped == 1) {
            PURR_CHECK(strstr(c, "{\"system 0\", NULL, 0u, 0u}") != NULL);
            PURR_CHECK(strstr(c, "{\"view 0\", NULL, 0u, 0u}") != NULL);
        } else {
            PURR_CHECK(strstr(c, "asset_usage.purr\", 3u, 8u}") != NULL);
            PURR_CHECK(strstr(c, "asset_usage.purr\", 6u, 6u}") != NULL);
        }
        PURR_CHECK((strstr(c, "\"Debug.Assert(s.value >= 0);\"") != NULL) == (stripped != 1));
        PURR_CHECK(strstr(c, "\"keep authored messages\"") != NULL);
        PURR_CHECK((strstr(c, "\"SecretAsset_319a\"") != NULL) == (stripped != 1));
        void *pack = read_bytes(options.pack, &size);
        PURR_REQUIRE(pack);
        if (!stripped) { first_pack = pack; first_pack_size = size; }
        else {
            PURR_CHECK(size == first_pack_size && memcmp(pack, first_pack, size) == 0);
            free(pack);
        }
        char *names = read_bytes(ASSET_USAGE_WORK "/private_names.names", &size);
        if (stripped == 1) {
            PURR_REQUIRE(names);
            PURR_CHECK(strstr(names, "system 0\tSecretSimulation_47db\n") != NULL);
            PURR_CHECK(strstr(names, "view 0\tSecretPresentation_8fa2\n") != NULL);
            PURR_CHECK(strstr(names, "asset_usage.purr") != NULL);
            PURR_CHECK(strstr(names, "\tSecretAsset_319a\n") != NULL);
        } else PURR_CHECK(names == NULL);
        free(names);
        free(c);
        done();
    }
    free(first_header);
    free(first_pack);
}

// A mesh or an image's grid is a value a game can hold with no asset declared: its header has no asset API then
PURR_TEST(mesh_and_grid_value_headers_do_not_depend_on_assets)
{
    static const char *const sources[] = {
        "scene Main { }",
        "scene Main { } Mesh<Vertex3> Keep(Mesh<Vertex3> mesh) { return mesh; }",
        "scene Main { } local singleton Saved { Mesh<Vertex3> mesh; Grid2<Color> image; }",
        "scene Main { } component Saved { local Mesh<Vertex3> mesh; }",
        "scene Main { } view Check() { Mesh<Vertex3> mesh = default; Debug.Log($\"{mesh.vertices.count}\"); }",
        "scene Main { } Mesh<Vertex3>? Keep(Mesh<Vertex3>? mesh) { return mesh; }"
    };
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    for (int i = 0; i < (int)(sizeof sources / sizeof sources[0]); i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p);
        const codegen_options options = {.name = "mesh_values", .out_dir = ASSET_USAGE_WORK};
        PURR_REQUIRE(codegen(p, &options));
        size_t length;
        char *h = read_bytes(ASSET_USAGE_WORK "/mesh_values.h", &length);
        PURR_REQUIRE(h);
        PURR_CHECK(strstr(h, "PURR_HAS_ASSETS") == NULL);
        free(h);
        done();
    }
}

PURR_TEST(asset_usage_unused_animation_content_does_not_change_the_stripped_header)
{
    static const char *const sources[] = {
        "asset AnimationCatalog unused = \"animations/clips/a.gltf\";\nscene Main { }\n",
        "asset AnimationCatalog unused = \"animations/clips/b.gltf\";\nscene Main { }\n"
    };
    PURR_REQUIRE(folder_make(ASSET_USAGE_WORK));
    char *first = NULL;
    for (int i = 0; i < 2; i++) {
        program *p = checked(sources[i]);
        PURR_REQUIRE(p);
        const codegen_options options = {.name = "identity", .out_dir = ASSET_USAGE_WORK, .strip_unused_assets = true};
        PURR_REQUIRE(codegen(p, &options));
        size_t size;
        char *h = read_bytes(ASSET_USAGE_WORK "/identity.h", &size);
        PURR_REQUIRE(h);
        if (i) { PURR_CHECK(strcmp(first, h) == 0); free(h); }
        else first = h;
        done();
    }
    free(first);
}

PURR_TEST(asset_usage_iterative_walk_handles_shared_and_deep_expression_graphs)
{
    program *p = program_new();
    decl *used = NEW(decl), *unused = NEW(decl), *helper = NEW(decl);
    used->kind = unused->kind = DECL_ASSET;
    helper->kind = DECL_FUNCTION;
    vec_push(p->assets, unused);
    vec_push(p->assets, used);
    vec_push(p->decls, unused);
    vec_push(p->decls, used);
    vec_push(p->decls, helper);
    expr *e = NEW(expr);
    e->kind = E_NAME;
    e->bind = BIND_ASSET;
    e->constant = used;
    for (int i = 0; i < 100000; i++) {
        expr *parent = NEW(expr);
        parent->kind = E_BINARY;
        parent->lhs = e;
        parent->rhs = e;
        e = parent;
    }
    // Resolved recursive helpers and repeated operands must be visited once.
    e->method = helper;
    helper->value = e;
    program_strip_unused_assets(p);
    PURR_CHECK(p->assets.count == 1 && p->assets.items[0] == used);
    done();
}
