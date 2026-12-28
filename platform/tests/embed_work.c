// Long work another program starts on Purr's worker threads (purr/embed.h, purr_embed_work):
// platform/tests/embed_work.purr's `[Embed] local worker`s, their inputs laid out here as the schema says and their
// results read from the packets they come back as.

#ifndef _WIN32
#define _DEFAULT_SOURCE // nanosleep under strict C
#endif

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
__declspec(dllimport) void __stdcall Sleep(unsigned long ms);
#endif

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/embed_view.h"
#include "purr/run.h"
#include "purr/host.h"
#include "purr_test.h"

static char program[] = "embed";

static purr_embed *start(void)
{
    static char *argv[] = {program, (char *)"--start"};
    return purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
}

static void frames(purr_embed *e, const int count)
{
    for (int i = 0; i < count; i++) purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
}

// A frame, and a moment for the workers' threads: on a busy machine hundreds of frames with no pause between them are over
// before a worker's thread has a turn
static void frame_and_rest(purr_embed *e)
{
    frames(e, 1);
#ifdef _WIN32
    Sleep(1);
#else
    nanosleep(&(struct timespec){0, 1000000}, NULL);
#endif
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

// The packet's section of `kind` (of `type`, or any for -1): its count, its type and its values
static const uint8_t *section(const uint8_t *p, const uint32_t size, const uint32_t kind, const int32_t type, uint32_t *count,
                              uint32_t *found)
{
    const uint32_t entities = u32_at(p, 36), sections = u32_at(p, 40);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < sections; s++) {
        at = (at + 7u) & ~7u;
        if (at + PURR_PACKET_SECTION > size) return NULL;
        const uint32_t k = u32_at(p, at), t = u32_at(p, at + 4), n = u32_at(p, at + 8), bytes = u32_at(p, at + 16);
        if (k == kind && (type < 0 || (int32_t)t == type)) {
            *count = n;
            if (found) *found = t;
            return p + at + PURR_PACKET_SECTION;
        }
        at += PURR_PACKET_SECTION + bytes;
    }
    return NULL;
}

static const uint8_t *strings_entry(const uint8_t *p, const uint32_t size, const uint64_t handle, uint32_t *length)
{
    uint32_t count = 0;
    const uint8_t *entries = section(p, size, PURR_PACKET_STRINGS, -1, &count, NULL);
    *length = 0;
    if (!entries || handle == 0 || handle > count) return NULL;
    *length = u32_at(entries, (uint32_t)(handle - 1u) * 8u + 4u);
    return entries + count * 8u + u32_at(entries, (uint32_t)(handle - 1u) * 8u);
}

static bool packet_text(const uint8_t *p, const uint32_t size, const uint64_t handle, const char *text)
{
    uint32_t length = 0;
    const uint8_t *at = strings_entry(p, size, handle, &length);
    return at && length == strlen(text) && memcmp(at, text, length) == 0;
}

// Inputs as the other program gives them: the value's bytes, then what follows them (a count, its {offset, length}
// entries, their bytes), each entry's handle its place + 1
typedef struct given_value {
    uint8_t held[4096];
    uint32_t held_size;
    uint32_t entries[32][2];
    uint32_t count;
} given_value;

static uint32_t given_entry(given_value *g, const void *bytes, const uint32_t size)
{
    PURR_CHECK(g->count < 32u && g->held_size + size <= sizeof g->held);
    if (g->count >= 32u || g->held_size + size > sizeof g->held) return 0u;
    memcpy(g->held + g->held_size, bytes, size);
    g->entries[g->count][0] = g->held_size;
    g->entries[g->count][1] = size;
    g->held_size += size;
    return ++g->count;
}

static uint32_t given_text(given_value *g, const char *text)
{
    return given_entry(g, text, (uint32_t)strlen(text));
}

static uint32_t given_bytes(const given_value *g, const void *value, const uint32_t size, uint8_t *out)
{
    memcpy(out, value, size);
    memcpy(out + size, &g->count, 4);
    memcpy(out + size + 4u, g->entries, (size_t)g->count * 8u);
    memcpy(out + size + 4u + g->count * 8u, g->held, g->held_size);
    return size + 4u + g->count * 8u + g->held_size;
}

// The schema's place of the worker `name`, and the types of its inputs and its result (-1 for none), read from the
// schema's "workers" as another program reads them
static int32_t worker_named(purr_embed *e, const char *name, int32_t *inputs, int32_t *result)
{
    uint32_t size = 0;
    const char *schema = purr_embed_schema(e, &size);
    const char *at = schema ? strstr(schema, "\"workers\":[") : NULL;
    if (!at) return -1;
    at += strlen("\"workers\":[");
    char want[96];
    snprintf(want, sizeof want, "{\"name\":\"%s\",\"inputs\":", name);
    for (int32_t place = 0; *at == '{'; place++) {
        const char *end = strchr(at, '}');
        if (!end) return -1;
        if (strncmp(at, want, strlen(want)) == 0) {
            int in = 0, out = 0;
            if (sscanf(at + strlen(want), "%d,\"result\":%d", &in, &out) != 2) return -1;
            if (inputs) *inputs = in;
            if (result) *result = out;
            return place;
        }
        at = end + 1;
        if (*at == ',') at++;
    }
    return -1;
}

// Frames until the work `id` is no longer pending, some hundreds at most: what became of it
static purr_embed_work_state finish(purr_embed *e, const uint64_t id, const uint8_t **result, uint32_t *size)
{
    for (int i = 0; i < 600; i++) {
        const purr_embed_work_state state = purr_embed_work_result(e, id, result, size);
        if (state != PURR_EMBED_WORK_PENDING) return state;
        frame_and_rest(e);
    }
    return PURR_EMBED_WORK_PENDING;
}

// What a worker's result packet has of its result type: one value, `bytes` of it into `out`
static bool result_value(const uint8_t *p, const uint32_t size, const int32_t type, void *out, const uint32_t bytes)
{
    uint32_t count = 0;
    if (!p || size < PURR_PACKET_HEADER || u32_at(p, 0) != PURR_PACKET_MAGIC) return false;
    const uint8_t *at = section(p, size, PURR_PACKET_SINGLETON, type, &count, NULL);
    if (!at || count != 1u) return false;
    memcpy(out, at, bytes);
    return true;
}

static uint64_t start_sum(purr_embed *e, const int32_t sum, const int32_t *values, const uint32_t count, const uint32_t priority)
{
    given_value g = {0};
    purr_list list = {given_entry(&g, values, count * (uint32_t)sizeof *values)};
    static uint8_t bytes[8192];
    const uint32_t size = given_bytes(&g, &list, sizeof list, bytes);
    return purr_embed_work(e, (uint32_t)sum, priority, bytes, size);
}

// The schema lists the workers another program starts, in the order they're written, each with the types of its inputs
// (its parameters, by their names) and of its result (one field, `value`); one without [Embed] isn't among them.
PURR_TEST(embed_work_schema_lists_the_workers)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    uint32_t size = 0;
    const char *schema = purr_embed_schema(e, &size);
    PURR_REQUIRE(schema != NULL);
    int32_t inputs = 0, result = 0;
    const int32_t first = (int32_t)purr_game_layout.type_count; // The game has no command and hears no event
    PURR_CHECK(worker_named(e, "Build", &inputs, &result) == 0 && inputs == first && result == first + 1);
    PURR_CHECK(worker_named(e, "Sum", &inputs, &result) == 1 && inputs == first + 2 && result == first + 3);
    PURR_CHECK(worker_named(e, "Hello", &inputs, &result) == 2 && inputs == -1 && result == first + 4);
    PURR_CHECK(worker_named(e, "Nothing", &inputs, &result) == 3 && inputs == -1 && result == -1);
    PURR_CHECK(worker_named(e, "Lit", &inputs, &result) == 4 && inputs == first + 5 && result == first + 6);
    PURR_CHECK(worker_named(e, "Find", &inputs, &result) == 5 && inputs == first + 7 && result == first + 8);
    PURR_CHECK(worker_named(e, "Named", &inputs, &result) == 6 && inputs == first + 9 && result == first + 10);
    PURR_CHECK(worker_named(e, "Checked", &inputs, &result) == 7 && inputs == first + 11 && result == first + 12);
    PURR_CHECK(worker_named(e, "Even", &inputs, &result) == 8 && inputs == first + 13 && result == first + 14);
    PURR_CHECK(worker_named(e, "Private", NULL, NULL) == -1);
    PURR_CHECK(strstr(schema, "{\"name\":\"Build.inputs\",\"kind\":\"work\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"Build.result\",\"kind\":\"work\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"input\",\"type\":\"MeshInput\",\"kind\":\"struct\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"scale\",\"type\":\"int\",\"kind\":\"int\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"values\",\"type\":\"List<int>\",\"kind\":\"list\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"value\",\"type\":\"string\",\"kind\":\"text\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"cells\",\"type\":\"Grid2<byte>\",\"kind\":\"grid\"") != NULL);
    // A T? is the struct a T? field is: the value and whether there is one
    PURR_CHECK(type_named("float?") >= 0 && type_named("Point?") >= 0 && type_named("string?") >= 0);
    PURR_CHECK(strstr(schema, "{\"name\":\"above\",\"type\":\"float?\",\"kind\":\"struct\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"value\",\"type\":\"Point?\",\"kind\":\"struct\"") != NULL);
    purr_embed_destroy(e);
}

// A worker given a struct of text, a list of structs, a map and a set, and a number beside it, returns a struct of
// lists and text: what local code's call of it would.
PURR_TEST(embed_work_takes_and_returns_values)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t result_type = -1;
    const int32_t build = worker_named(e, "Build", NULL, &result_type);
    PURR_REQUIRE(build >= 0 && result_type >= 0);

    given_value g = {0};
    struct { MeshInput input; int32_t scale; } in;
    memset(&in, 0, sizeof in);
    in.input.seed = 100;
    const Point points[3] = {{1.0f, 2.0f}, {10.0f, 20.0f}, {3.0f, 4.5f}};
    in.input.points.at = given_entry(&g, points, sizeof points);
    in.input.name.at = given_text(&g, "mesh");
    uint8_t weights[8u + 2u * sizeof(purr_text) + 8u] = {0};
    const uint32_t two = 2u, one = 1u;
    memcpy(weights, &two, 4);
    const purr_text keys[2] = {{given_text(&g, "a")}, {given_text(&g, "bb")}};
    memcpy(weights + 8u, keys, sizeof keys);
    const int32_t weight_values[2] = {5, 7};
    memcpy(weights + 8u + sizeof keys, weight_values, sizeof weight_values);
    const uint32_t weights_handle = given_entry(&g, weights, sizeof weights);
    memcpy(&in.input.weights, &weights_handle, 4);
    uint8_t skip[16] = {0};
    const int32_t skipped = 1;
    memcpy(skip, &one, 4);
    memcpy(skip + 8u, &skipped, sizeof skipped);
    const uint32_t skip_handle = given_entry(&g, skip, sizeof skip);
    memcpy(&in.input.skip, &skip_handle, 4);
    in.scale = 2;
    static uint8_t bytes[8192];
    const uint32_t size = given_bytes(&g, &in, sizeof in, bytes);

    const uint64_t id = purr_embed_work(e, (uint32_t)build, 0u, bytes, size);
    PURR_REQUIRE(id != 0u);
    memset(bytes, 0xEE, sizeof bytes); // The inputs were copied: what the other program does with its own is its own
    const uint8_t *p = NULL;
    uint32_t psize = 0;
    PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
    PURR_CHECK(purr_embed_work_next(e) == id && purr_embed_work_next(e) == 0u); // Said once
    MeshData made;
    PURR_REQUIRE(result_value(p, psize, result_type, &made, sizeof made));
    PURR_CHECK(made.total == 112 && packet_text(p, psize, made.label.at, "mesh built"));
    uint32_t length = 0;
    const uint8_t *list = strings_entry(p, psize, made.heights.at, &length);
    PURR_REQUIRE(list && length == 2u * sizeof(float));
    float heights[2];
    memcpy(heights, list, sizeof heights);
    PURR_CHECK(heights[0] == 6.0f && heights[1] == 15.0f); // The second point is skipped
    list = strings_entry(p, psize, made.words.at, &length);
    PURR_REQUIRE(list && length == 2u * sizeof(purr_text));
    purr_text words[2];
    memcpy(words, list, sizeof words);
    PURR_CHECK(packet_text(p, psize, words[0].at, "a") && packet_text(p, psize, words[1].at, "bb"));
    // Its result is the other program's until it says it's done with it
    frames(e, 3);
    const uint8_t *again = NULL;
    PURR_CHECK(purr_embed_work_result(e, id, &again, &length) == PURR_EMBED_WORK_RESULT && again == p && length == psize);
    purr_embed_work_end(e, id);
    PURR_CHECK(purr_embed_work_result(e, id, &again, &length) == PURR_EMBED_WORK_UNKNOWN && again == NULL);
    purr_embed_destroy(e);
}

// Text alone, nothing at all, and a grid in chunks that aren't the game's own
PURR_TEST(embed_work_takes_nothing_text_and_a_grid)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t hello_type = -1, lit_type = -1, none = 0;
    const int32_t hello = worker_named(e, "Hello", NULL, &hello_type), nothing = worker_named(e, "Nothing", &none, &none);
    const int32_t lit = worker_named(e, "Lit", NULL, &lit_type);
    PURR_REQUIRE(hello >= 0 && nothing >= 0 && lit >= 0);

    const uint64_t said = purr_embed_work(e, (uint32_t)hello, 0u, NULL, 0u);
    const uint64_t did = purr_embed_work(e, (uint32_t)nothing, 2u, NULL, 0u);
    PURR_REQUIRE(said != 0u && did != 0u && said != did);
    const uint8_t *p = NULL;
    uint32_t psize = 0, count = 0;
    PURR_REQUIRE(finish(e, said, &p, &psize) == PURR_EMBED_WORK_RESULT);
    purr_text text;
    PURR_REQUIRE(result_value(p, psize, hello_type, &text, sizeof text));
    PURR_CHECK(packet_text(p, psize, text.at, "hello from a worker"));
    PURR_REQUIRE(finish(e, did, &p, &psize) == PURR_EMBED_WORK_RESULT);
    PURR_CHECK(p && psize >= PURR_PACKET_HEADER && section(p, psize, PURR_PACKET_SINGLETON, -1, &count, NULL) == NULL);
    purr_embed_work_end(e, said);
    purr_embed_work_end(e, did);

    // One chunk of 2 by 2 at (2, 3): cells (4, 6), (5, 6), (4, 7) and (5, 7)
    given_value g = {0};
    struct { purr_grid cells; int32_t above; } in;
    memset(&in, 0, sizeof in);
    uint8_t cells[48 + 16 + 8] = {0};
    const int32_t head[12] = {2, 1, 1, 1, 0, 10, 10, 0, 1, 0, 0, 0};
    memcpy(cells, head, sizeof head);
    const int32_t place[3] = {2, 3, 0};
    memcpy(cells + 48, place, sizeof place);
    cells[48 + 16 + 0] = 1;
    cells[48 + 16 + 1] = 5;
    cells[48 + 16 + 3] = 9;
    in.cells.at = given_entry(&g, cells, sizeof cells);
    in.above = 3;
    static uint8_t bytes[4096];
    const uint32_t size = given_bytes(&g, &in, sizeof in, bytes);
    const uint64_t counted = purr_embed_work(e, (uint32_t)lit, 1u, bytes, size);
    PURR_REQUIRE(counted != 0u);
    PURR_REQUIRE(finish(e, counted, &p, &psize) == PURR_EMBED_WORK_RESULT);
    int32_t above = -1;
    PURR_REQUIRE(result_value(p, psize, lit_type, &above, sizeof above));
    PURR_CHECK(above == 2);
    purr_embed_work_end(e, counted);
    purr_embed_destroy(e);
}

// A value that may not be there goes in and comes back as a `T?` field does: the value and whether there is one
PURR_TEST(embed_work_takes_and_returns_optionals)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t find_type = -1, named_type = -1;
    const int32_t find = worker_named(e, "Find", NULL, &find_type), named = worker_named(e, "Named", NULL, &named_type);
    PURR_REQUIRE(find >= 0 && named >= 0 && find_type >= 0 && named_type >= 0);
    static uint8_t bytes[4096];
    const uint8_t *p = NULL;
    uint32_t psize = 0;
    const Point points[3] = {{1.0f, 2.0f}, {10.0f, 20.0f}, {30.0f, 4.5f}};

    // Above 5: the second point. Above nothing, which is 0: the first. Above 100: none.
    const struct { bool has; float above; bool found; float x; } cases[] = {
        {true, 5.0f, true, 10.0f}, {false, 77.0f, true, 1.0f}, {true, 100.0f, false, 0.0f}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        given_value g = {0};
        struct { purr_list points; purr_optional_float above; } in;
        memset(&in, 0, sizeof in);
        in.points.at = given_entry(&g, points, sizeof points);
        in.above.value = cases[i].above; // A value it says it hasn't is no value: zero
        in.above.ok = cases[i].has;
        const uint64_t id = purr_embed_work(e, (uint32_t)find, 0u, bytes, given_bytes(&g, &in, sizeof in, bytes));
        PURR_REQUIRE(id != 0u);
        PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
        purr_optional_Point found;
        PURR_REQUIRE(result_value(p, psize, find_type, &found, sizeof found));
        PURR_CHECK(found.ok == cases[i].found && found.value.x == cases[i].x);
        purr_embed_work_end(e, id);
    }

    // Text that's there, and text that isn't
    for (int times = 2; times >= 0; times -= 2) {
        given_value g = {0};
        struct { purr_optional_string name; int32_t times; } in;
        memset(&in, 0, sizeof in);
        in.name.value.at = given_text(&g, "ab");
        in.name.ok = true;
        in.times = times;
        const uint64_t id = purr_embed_work(e, (uint32_t)named, 0u, bytes, given_bytes(&g, &in, sizeof in, bytes));
        PURR_REQUIRE(id != 0u);
        PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
        purr_optional_string made;
        PURR_REQUIRE(result_value(p, psize, named_type, &made, sizeof made));
        if (times) PURR_CHECK(made.ok && packet_text(p, psize, made.value.at, "abab"));
        else PURR_CHECK(!made.ok && made.value.at == 0u);
        purr_embed_work_end(e, id);
    }
    given_value none = {0};
    struct { purr_optional_string name; int32_t times; } in;
    memset(&in, 0, sizeof in);
    in.times = 3;
    const uint64_t id = purr_embed_work(e, (uint32_t)named, 0u, bytes, given_bytes(&none, &in, sizeof in, bytes));
    PURR_REQUIRE(id != 0u);
    PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
    purr_optional_string made;
    PURR_REQUIRE(result_value(p, psize, named_type, &made, sizeof made));
    PURR_CHECK(!made.ok);
    purr_embed_work_end(e, id);
    purr_embed_destroy(e);
}

// A worker that can fail says which it did: `ok` with its `value`, or its `error`, the other zeros
PURR_TEST(embed_work_returns_a_failure)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t checked_type = -1, even_type = -1;
    const int32_t checked = worker_named(e, "Checked", NULL, &checked_type), even = worker_named(e, "Even", NULL, &even_type);
    PURR_REQUIRE(checked >= 0 && even >= 0 && checked_type >= 0 && even_type >= 0);
    uint32_t schema_size = 0;
    const char *schema = purr_embed_schema(e, &schema_size);
    PURR_REQUIRE(schema != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"error\",\"type\":\"Why\",\"kind\":\"struct\"") != NULL);
    PURR_CHECK(strstr(schema, "{\"name\":\"ok\",\"type\":\"bool\",\"kind\":\"bool\"") != NULL);
    static uint8_t bytes[4096];
    const uint8_t *p = NULL;
    uint32_t psize = 0;

    const struct { const char *given; bool ok; const char *value; int32_t refusal; const char *said; } cases[] = {
        {"abc", true, "abc?", 0, ""}, {"", false, "", 1, "nothing to check"}, {"abcdef", false, "", 2, "abcdef is too long"}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        given_value g = {0};
        purr_text in = {0};
        if (cases[i].given[0]) in.at = given_text(&g, cases[i].given);
        const uint64_t id = purr_embed_work(e, (uint32_t)checked, 0u, bytes, given_bytes(&g, &in, sizeof in, bytes));
        PURR_REQUIRE(id != 0u);
        PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
        struct { purr_text value; Why error; bool ok; } made;
        PURR_REQUIRE(result_value(p, psize, checked_type, &made, sizeof made));
        PURR_CHECK(made.ok == cases[i].ok && (int32_t)made.error.refusal == cases[i].refusal);
        if (made.ok) PURR_CHECK(packet_text(p, psize, made.value.at, cases[i].value) && made.error.said.at == 0u);
        else PURR_CHECK(packet_text(p, psize, made.error.said.at, cases[i].said) && made.value.at == 0u);
        purr_embed_work_end(e, id);
    }
    // Nothing given back, and it can still fail
    for (int32_t value = 4; value <= 5; value++) {
        const uint64_t id = purr_embed_work(e, (uint32_t)even, 0u, &value, sizeof value);
        PURR_REQUIRE(id != 0u);
        PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
        struct { Refusal error; bool ok; } made;
        PURR_REQUIRE(result_value(p, psize, even_type, &made, sizeof made));
        PURR_CHECK(made.ok == (value == 4) && (int32_t)made.error == (value == 4 ? 0 : 2));
        purr_embed_work_end(e, id);
    }
    purr_embed_destroy(e);
}

// More work than the game has room for at once waits for it, and all of it is done: each with its own inputs. Local
// code's own call of the same worker goes on beside it.
PURR_TEST(embed_work_waits_for_room)
{
    enum { MANY = 300 };
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t sum_type = -1;
    const int32_t sum = worker_named(e, "Sum", NULL, &sum_type);
    PURR_REQUIRE(sum >= 0);
    static uint64_t ids[MANY];
    for (int32_t i = 0; i < MANY; i++) {
        const int32_t values[3] = {i, i * 2, 7};
        ids[i] = start_sum(e, sum, values, 3u, (uint32_t)(i % 3));
        PURR_REQUIRE(ids[i] != 0u);
    }
    for (int32_t i = 0; i < MANY; i++) {
        const uint8_t *p = NULL;
        uint32_t psize = 0;
        PURR_REQUIRE(finish(e, ids[i], &p, &psize) == PURR_EMBED_WORK_RESULT);
        int32_t total = -1;
        PURR_REQUIRE(result_value(p, psize, sum_type, &total, sizeof total));
        PURR_CHECK(total == i * 3 + 7);
        purr_embed_work_end(e, ids[i]);
    }
    // Each ended once
    uint32_t told = 0;
    while (purr_embed_work_next(e)) told++;
    PURR_CHECK(told == 0u); // ...and an ended one is not told of

    // The game's own view started the same worker (Adding): 1 + 2 + 3 + 4, and Private's 1
    const int32_t added_type = type_named("Added");
    PURR_REQUIRE(added_type >= 0);
    Added added = {0};
    for (int i = 0; i < 600 && !added.done; i++) {
        frame_and_rest(e);
        uint32_t size = 0, count = 0;
        const uint8_t *p = purr_embed_view(e, &size);
        const uint8_t *at = p ? section(p, size, PURR_PACKET_SINGLETON, added_type, &count, NULL) : NULL;
        if (at && count == 1u) memcpy(&added, at, sizeof added);
    }
    PURR_CHECK(added.done && added.total == 11);
    purr_embed_destroy(e);
}

// Inputs that aren't the worker's are refused, and say so; a worker the game hasn't starts nothing.
PURR_TEST(embed_work_refuses_what_is_not_its_inputs)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t sum_type = -1;
    const int32_t sum = worker_named(e, "Sum", NULL, &sum_type), build = worker_named(e, "Build", NULL, NULL);
    PURR_REQUIRE(sum >= 0 && build >= 0);
    PURR_CHECK(purr_embed_work(e, 99u, 0u, NULL, 0u) == 0u);
    uint8_t few[4] = {0};
    PURR_CHECK(purr_embed_work(e, (uint32_t)sum, 0u, NULL, 8u) == 0u); // Bytes it says it has, and hasn't

    const uint8_t *p = NULL;
    uint32_t psize = 0;
    // Too few bytes for its inputs
    uint64_t id = purr_embed_work(e, (uint32_t)sum, 0u, few, sizeof few);
    PURR_REQUIRE(id != 0u);
    PURR_CHECK(finish(e, id, &p, &psize) == PURR_EMBED_WORK_REFUSED && p == NULL);
    PURR_CHECK(purr_embed_work_next(e) == id);
    purr_embed_work_end(e, id);
    // A list that names an entry past what follows
    purr_list list = {5u};
    uint8_t bytes[64] = {0};
    memcpy(bytes, &list, sizeof list);
    id = purr_embed_work(e, (uint32_t)sum, 0u, bytes, (uint32_t)sizeof list + 4u);
    PURR_REQUIRE(id != 0u);
    PURR_CHECK(finish(e, id, &p, &psize) == PURR_EMBED_WORK_REFUSED);
    purr_embed_work_end(e, id);
    // A list whose bytes aren't whole elements
    given_value g = {0};
    const uint8_t odd[6] = {1, 0, 0, 0, 2, 0};
    list.at = given_entry(&g, odd, sizeof odd);
    id = purr_embed_work(e, (uint32_t)sum, 0u, bytes, given_bytes(&g, &list, sizeof list, bytes));
    PURR_REQUIRE(id != 0u);
    PURR_CHECK(finish(e, id, &p, &psize) == PURR_EMBED_WORK_REFUSED);
    purr_embed_work_end(e, id);
    // Text that isn't UTF-8
    given_value h = {0};
    struct { MeshInput input; int32_t scale; } in;
    memset(&in, 0, sizeof in);
    const uint8_t broken[2] = {0xC3, 0x28};
    in.input.name.at = given_entry(&h, broken, sizeof broken);
    static uint8_t big[4096];
    id = purr_embed_work(e, (uint32_t)build, 0u, big, given_bytes(&h, &in, sizeof in, big));
    PURR_REQUIRE(id != 0u);
    PURR_CHECK(finish(e, id, &p, &psize) == PURR_EMBED_WORK_REFUSED);
    purr_embed_work_end(e, id);
    // ...and what's right after all that still works
    const int32_t values[2] = {20, 22};
    id = start_sum(e, sum, values, 2u, 0u);
    PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
    int32_t total = 0;
    PURR_CHECK(result_value(p, psize, sum_type, &total, sizeof total) && total == 42);
    purr_embed_work_end(e, id);
    purr_embed_destroy(e);
}

PURR_TEST(embed_work_without_match)
{
    const purr_jobs *ticks = purr_platform_jobs();
    PURR_CHECK(!purr_embed_workers_create(&purr_host_game_api, 0));
    purr_embed *queue = purr_embed_workers_create(&purr_host_game_api, PURR_HOST_SHAPE);
    PURR_REQUIRE(queue != NULL);
    PURR_CHECK(purr_platform_jobs() == ticks);
    int32_t type = -1;
    const int32_t sum = worker_named(queue, "Sum", NULL, &type);
    PURR_REQUIRE(sum >= 0);
    int32_t values[] = {7, 9};
    const uint64_t id = start_sum(queue, sum, values, 2u, 2u);
    PURR_REQUIRE(id);
    purr_embed_work_priority(queue, id, 1u);
    const uint64_t cancelled = start_sum(queue, sum, values, 2u, 0u);
    purr_embed_work_end(queue, cancelled);
    values[0] = 100;
    purr_embed *game = start();
    PURR_REQUIRE(game != NULL);
    frames(game, 1);
    while (!purr_embed_work_next(queue)) purr_embed_workers_frame(queue);
    const uint8_t *p = NULL;
    uint32_t size = 0;
    PURR_REQUIRE(purr_embed_work_result(queue, id, &p, &size) == PURR_EMBED_WORK_RESULT);
    int32_t total = 0;
    PURR_CHECK(result_value(p, size, type, &total, sizeof total) && total == 16);
    PURR_CHECK(purr_embed_work_result(queue, cancelled, NULL, NULL) == PURR_EMBED_WORK_UNKNOWN);
    PURR_CHECK(!purr_embed_work_next(game));
    purr_embed_destroy(game);
    PURR_CHECK(start_sum(queue, sum, values, 2u, 0u));
    purr_embed_destroy(queue);
}

// Work ended while it's pending is abandoned, and nothing is said of it; a priority changed leaves its result as it
// would have been; what's still pending as the embed is destroyed goes with it.
PURR_TEST(embed_work_ends_and_changes_priority)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    int32_t sum_type = -1;
    const int32_t sum = worker_named(e, "Sum", NULL, &sum_type);
    PURR_REQUIRE(sum >= 0);
    const int32_t values[2] = {1, 2};
    uint64_t ids[100];
    for (int i = 0; i < 100; i++) ids[i] = start_sum(e, sum, values, 2u, 2u);
    for (int i = 0; i < 100; i += 2) purr_embed_work_end(e, ids[i]); // Running, waiting for a thread or for room
    for (int i = 1; i < 100; i += 2) purr_embed_work_priority(e, ids[i], (uint32_t)(i % 4 == 1 ? 1u : 0u));
    purr_embed_work_priority(e, ids[0], 1u); // One that ended: nothing
    purr_embed_work_priority(e, 123456u, 1u);
    purr_embed_work_end(e, 123456u);
    for (int i = 1; i < 100; i += 2) {
        const uint8_t *p = NULL;
        uint32_t psize = 0;
        PURR_REQUIRE(finish(e, ids[i], &p, &psize) == PURR_EMBED_WORK_RESULT);
        int32_t total = 0;
        PURR_CHECK(result_value(p, psize, sum_type, &total, sizeof total) && total == 3);
    }
    for (int i = 0; i < 100; i += 2) PURR_CHECK(purr_embed_work_result(e, ids[i], NULL, NULL) == PURR_EMBED_WORK_UNKNOWN);
    uint32_t told = 0;
    for (uint64_t id; (id = purr_embed_work_next(e)) != 0u; told++) PURR_CHECK(id % 2u == ids[1] % 2u);
    PURR_CHECK(told == 50u);
    // Left pending, and with results nobody took
    for (int i = 0; i < 40; i++) PURR_CHECK(start_sum(e, sum, values, 2u, 0u) != 0u);
    purr_embed_destroy(e);
    // Nothing of another embed's
    PURR_CHECK(purr_embed_work_result(e, ids[1], NULL, NULL) == PURR_EMBED_WORK_UNKNOWN);
    PURR_CHECK(purr_embed_work(e, (uint32_t)sum, 0u, NULL, 0u) == 0u);
}

// The shared schema reader and value builder (purr/embed_view.h), as an engine's binding uses them: the workers by
// their names, a worker's inputs built as a command's values are, and its result read from the packet it comes back as.
PURR_TEST(embed_work_by_the_shared_schema_and_builder)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    frames(e, 2);
    uint32_t size = 0;
    const char *json = purr_embed_schema(e, &size);
    char error[256] = "";
    purr_view_schema *schema = purr_view_schema_parse(json, size, error, sizeof error);
    PURR_REQUIRE(schema != NULL);
    const int32_t sum = purr_view_schema_find_worker(schema, "Sum");
    const int32_t nothing = purr_view_schema_find_worker(schema, "Nothing");
    const int32_t checked = purr_view_schema_find_worker(schema, "Checked");
    PURR_REQUIRE(sum >= 0 && nothing >= 0 && checked >= 0);
    PURR_CHECK(purr_view_schema_find_worker(schema, "Private") < 0);
    PURR_CHECK(schema->workers[nothing].inputs < 0 && schema->workers[nothing].result < 0);
    PURR_CHECK(strcmp(schema->workers[sum].name, "Sum") == 0);

    // A list in, a number back
    purr_view_command_builder b = {0};
    const purr_view_worker *w = &schema->workers[sum];
    PURR_REQUIRE(w->inputs >= 0 && w->result >= 0);
    const int32_t values[4] = {1, 2, 3, 36};
    PURR_REQUIRE(purr_view_cmd_begin(&b, schema, (uint32_t)w->inputs));
    PURR_REQUIRE(purr_view_cmd_set_list(&b, "values", values, 4u, (uint32_t)sizeof values[0]));
    const uint8_t *bytes = NULL;
    uint32_t given = 0;
    PURR_REQUIRE(purr_view_cmd_finish(&b, &bytes, &given));
    uint64_t id = purr_embed_work(e, (uint32_t)sum, 0u, bytes, given);
    PURR_REQUIRE(id != 0u);
    const uint8_t *p = NULL;
    uint32_t psize = 0;
    PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
    purr_view_packet pkt = {0};
    purr_view_section sec = {0};
    PURR_REQUIRE(purr_view_packet_open(&pkt, p, psize, error, sizeof error));
    PURR_REQUIRE(purr_view_packet_singleton(&pkt, (uint32_t)w->result, &sec));
    uint32_t stride = 0;
    const uint8_t *value = purr_view_section_singleton_value(&sec, &stride);
    const purr_view_field *f = purr_view_type_find_field(purr_view_schema_type(schema, (uint32_t)w->result), "value", NULL);
    int32_t total = 0;
    PURR_CHECK(value && f && purr_view_read_i32(value, stride, f->offset, &total) && total == 42);
    purr_embed_work_end(e, id);

    // Text in, and text back
    w = &schema->workers[checked];
    PURR_REQUIRE(w->inputs >= 0 && w->result >= 0);
    PURR_REQUIRE(purr_view_cmd_begin(&b, schema, (uint32_t)w->inputs));
    PURR_REQUIRE(purr_view_cmd_set_cstr(&b, "value", "good"));
    PURR_REQUIRE(purr_view_cmd_finish(&b, &bytes, &given));
    id = purr_embed_work(e, (uint32_t)checked, 1u, bytes, given);
    PURR_REQUIRE(id != 0u);
    PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
    PURR_REQUIRE(purr_view_packet_open(&pkt, p, psize, error, sizeof error));
    PURR_REQUIRE(purr_view_packet_singleton(&pkt, (uint32_t)w->result, &sec));
    value = purr_view_section_singleton_value(&sec, &stride);
    f = purr_view_type_find_field(purr_view_schema_type(schema, (uint32_t)w->result), "value", NULL);
    purr_view_str text = {0};
    PURR_CHECK(value && f && purr_view_read_field_string(&pkt, value, stride, f, &text) && text.size == 5u
               && memcmp(text.data, "good?", 5u) == 0);
    purr_embed_work_end(e, id);

    // What nests, written at the schema's offsets: a struct of text, a list of structs, a map and a set
    const int32_t build = purr_view_schema_find_worker(schema, "Build");
    PURR_REQUIRE(build >= 0);
    w = &schema->workers[build];
    PURR_REQUIRE(w->inputs >= 0 && w->result >= 0);
    PURR_REQUIRE(purr_view_cmd_begin(&b, schema, (uint32_t)w->inputs));
    uint32_t in_size = 0;
    uint8_t *in = purr_view_cmd_value(&b, &in_size);
    const purr_view_type *inputs = purr_view_schema_type(schema, (uint32_t)w->inputs);
    const purr_view_field *input = purr_view_type_find_field(inputs, "input", NULL);
    PURR_REQUIRE(in && input && input->kind == PURR_VIEW_FIELD_STRUCT && input->ref >= 0 && in_size == inputs->size);
    const purr_view_type *mesh = purr_view_schema_type(schema, (uint32_t)input->ref);
    const purr_view_field *seed = purr_view_type_find_field(mesh, "seed", NULL), *points = purr_view_type_find_field(mesh, "points", NULL),
                          *name = purr_view_type_find_field(mesh, "name", NULL), *weights = purr_view_type_find_field(mesh, "weights", NULL),
                          *skip = purr_view_type_find_field(mesh, "skip", NULL);
    PURR_REQUIRE(seed && points && name && weights && skip);
    PURR_CHECK(points->kind == PURR_VIEW_FIELD_LIST && name->kind == PURR_VIEW_FIELD_TEXT && weights->kind == PURR_VIEW_FIELD_MAP
               && skip->kind == PURR_VIEW_FIELD_MAP);
    uint8_t *at = in + input->offset;
    const int32_t seeded = 100;
    memcpy(at + seed->offset, &seeded, 4);
    const Point placed[3] = {{1.0f, 2.0f}, {10.0f, 20.0f}, {3.0f, 4.5f}};
    uint32_t handle = purr_view_cmd_add_entry(&b, placed, sizeof placed);
    memcpy(at + points->offset, &handle, 4);
    handle = purr_view_cmd_add_entry(&b, "mesh", 4u);
    memcpy(at + name->offset, &handle, 4);
    uint8_t weighed[8u + 2u * sizeof(purr_text) + 8u] = {0};
    const uint32_t two = 2u, one = 1u;
    memcpy(weighed, &two, 4);
    const purr_text keys[2] = {{purr_view_cmd_add_entry(&b, "a", 1u)}, {purr_view_cmd_add_entry(&b, "bb", 2u)}};
    memcpy(weighed + 8u, keys, sizeof keys);
    const int32_t weight_values[2] = {5, 7};
    memcpy(weighed + 8u + sizeof keys, weight_values, sizeof weight_values);
    handle = purr_view_cmd_add_entry(&b, weighed, sizeof weighed);
    memcpy(at + weights->offset, &handle, 4);
    uint8_t skipped[16] = {0};
    memcpy(skipped, &one, 4);
    memcpy(skipped + 8u, &one, 4);
    handle = purr_view_cmd_add_entry(&b, skipped, sizeof skipped);
    memcpy(at + skip->offset, &handle, 4);
    PURR_CHECK(purr_view_cmd_add_entry(&b, NULL, 0u) == 0u); // An empty one is no entry, and nothing failed
    PURR_REQUIRE(purr_view_cmd_set_i32(&b, "scale", 2));
    PURR_REQUIRE(purr_view_cmd_finish(&b, &bytes, &given));
    id = purr_embed_work(e, (uint32_t)build, 0u, bytes, given);
    PURR_REQUIRE(id != 0u);
    PURR_REQUIRE(finish(e, id, &p, &psize) == PURR_EMBED_WORK_RESULT);
    PURR_REQUIRE(purr_view_packet_open(&pkt, p, psize, error, sizeof error));
    PURR_REQUIRE(purr_view_packet_singleton(&pkt, (uint32_t)w->result, &sec));
    value = purr_view_section_singleton_value(&sec, &stride);
    f = purr_view_type_find_field(purr_view_schema_type(schema, (uint32_t)w->result), "value", NULL);
    PURR_REQUIRE(value && f && f->kind == PURR_VIEW_FIELD_STRUCT && f->ref >= 0);
    const purr_view_type *data = purr_view_schema_type(schema, (uint32_t)f->ref);
    const purr_view_field *made_total = purr_view_type_find_field(data, "total", NULL), *heights = purr_view_type_find_field(data, "heights", NULL);
    PURR_REQUIRE(made_total && heights);
    purr_view_list high = {0};
    PURR_CHECK(purr_view_read_i32(value + f->offset, f->size, made_total->offset, &total) && total == 112);
    PURR_CHECK(purr_view_read_field_list(&pkt, value + f->offset, f->size, heights, &high) && high.count == 2u);
    purr_embed_work_end(e, id);

    // A command's builder takes no type that's neither a command's nor a worker's
    PURR_CHECK(!purr_view_cmd_begin(&b, schema, (uint32_t)type_named("MeshInput")));
    purr_view_cmd_free(&b);
    purr_view_schema_free(schema);
    purr_embed_destroy(e);
}

static uint64_t start_scale_list(purr_embed *e, const int32_t worker, const float *values, const uint32_t count,
                                 const float scale, const uint32_t priority, uint8_t **buf_out)
{
    struct { purr_list values; float scale; } in = {{1u}, scale};
    const uint32_t body_bytes = count * (uint32_t)sizeof(float);
    const uint32_t total = (uint32_t)sizeof in + 4u + 8u + body_bytes;
    uint8_t *buf = malloc(total);
    if (!buf) return 0u;
    memcpy(buf, &in, sizeof in);
    const uint32_t entry_count = 1u;
    const uint32_t entry[2] = {0u, body_bytes};
    memcpy(buf + sizeof in, &entry_count, 4u);
    memcpy(buf + sizeof in + 4u, entry, 8u);
    memcpy(buf + sizeof in + 12u, values, body_bytes);
    const uint64_t id = purr_embed_work(e, (uint32_t)worker, priority, buf, total);
    if (buf_out) *buf_out = buf;
    else free(buf);
    return id;
}

// Large multi-chunk lists on an independent worker queue: immediate input buffer mutation after submit,
// concurrent completed results keeping independent lifetime until purr_embed_work_end, recycled packet reuse,
// and prompt cancellation of a large strip-mined worker loop.
PURR_TEST(embed_work_large_owned_concurrent_and_cancelled)
{
    purr_embed *queue = purr_embed_workers_create(&purr_host_game_api, PURR_HOST_SHAPE);
    PURR_REQUIRE(queue != NULL);
    int32_t result_type = -1;
    const int32_t scale_worker = worker_named(queue, "ScaleList", NULL, &result_type);
    PURR_REQUIRE(scale_worker >= 0 && result_type >= 0);

    const uint32_t n = 32768u; // 128 KiB (> 8 list chunks)
    float *src = malloc(n * sizeof(float));
    PURR_REQUIRE(src != NULL);
    for (uint32_t i = 0; i < n; i++) src[i] = (float)(i & 1023u) * 0.25f;

    uint8_t *buf1 = NULL, *buf2 = NULL;
    const uint64_t id1 = start_scale_list(queue, scale_worker, src, n, 2.0f, 0u, &buf1);
    PURR_REQUIRE(id1 != 0u);
    // Clobber caller's packet bytes immediately after submit to verify owned capture.
    memset(buf1, 0xFF, 256u);
    free(buf1);

    const uint64_t id2 = start_scale_list(queue, scale_worker, src, n, 5.0f, 0u, &buf2);
    PURR_REQUIRE(id2 != 0u && id2 != id1);
    memset(buf2, 0xAA, 256u);
    free(buf2);

    const uint8_t *p1 = NULL, *p2 = NULL;
    uint32_t s1 = 0, s2 = 0;
    purr_embed_work_state st1 = PURR_EMBED_WORK_PENDING, st2 = PURR_EMBED_WORK_PENDING;
    while (st1 == PURR_EMBED_WORK_PENDING || st2 == PURR_EMBED_WORK_PENDING) {
        purr_embed_workers_frame(queue);
        if (st1 == PURR_EMBED_WORK_PENDING) st1 = purr_embed_work_result(queue, id1, &p1, &s1);
        if (st2 == PURR_EMBED_WORK_PENDING) st2 = purr_embed_work_result(queue, id2, &p2, &s2);
    }
    PURR_REQUIRE(st1 == PURR_EMBED_WORK_RESULT && st2 == PURR_EMBED_WORK_RESULT && p1 != NULL && p2 != NULL && p1 != p2);

    purr_list out1 = {0}, out2 = {0};
    PURR_REQUIRE(result_value(p1, s1, result_type, &out1, sizeof out1));
    PURR_REQUIRE(result_value(p2, s2, result_type, &out2, sizeof out2));
    uint32_t len1 = 0, len2 = 0;
    const uint8_t *raw1 = strings_entry(p1, s1, out1.at, &len1);
    const uint8_t *raw2 = strings_entry(p2, s2, out2.at, &len2);
    PURR_REQUIRE(raw1 && len1 == n * sizeof(float) && raw2 && len2 == n * sizeof(float));
    bool ok1 = true, ok2 = true;
    for (uint32_t i = 0; i < n; i++) {
        float v1 = 0.0f, v2 = 0.0f;
        memcpy(&v1, raw1 + (size_t)i * sizeof(float), sizeof v1);
        memcpy(&v2, raw2 + (size_t)i * sizeof(float), sizeof v2);
        ok1 &= v1 == src[i] * 2.0f + 1.0f;
        ok2 &= v2 == src[i] * 5.0f + 1.0f;
    }
    PURR_CHECK(ok1 && ok2);

    // Release both and submit a third job to exercise recycled packet buffer reuse.
    purr_embed_work_end(queue, id1);
    purr_embed_work_end(queue, id2);
    const uint64_t id3 = start_scale_list(queue, scale_worker, src, n, 3.0f, 0u, NULL);
    PURR_REQUIRE(id3 != 0u);
    const uint8_t *p3 = NULL;
    uint32_t s3 = 0;
    purr_embed_work_state st3 = PURR_EMBED_WORK_PENDING;
    while (st3 == PURR_EMBED_WORK_PENDING) {
        purr_embed_workers_frame(queue);
        st3 = purr_embed_work_result(queue, id3, &p3, &s3);
    }
    PURR_REQUIRE(st3 == PURR_EMBED_WORK_RESULT && p3 != NULL);
    purr_list out3 = {0};
    PURR_REQUIRE(result_value(p3, s3, result_type, &out3, sizeof out3));
    uint32_t len3 = 0;
    const uint8_t *raw3 = strings_entry(p3, s3, out3.at, &len3);
    PURR_REQUIRE(raw3 && len3 == n * sizeof(float));
    float first3 = 0.0f, last3 = 0.0f;
    memcpy(&first3, raw3, sizeof first3);
    memcpy(&last3, raw3 + (size_t)(n - 1u) * sizeof(float), sizeof last3);
    PURR_CHECK(first3 == src[0] * 3.0f + 1.0f && last3 == src[n - 1u] * 3.0f + 1.0f);
    purr_embed_work_end(queue, id3);

    // Cancel a large strip-mined worker loop immediately after submission.
    const uint32_t huge = 262144u;
    float *big = calloc(huge, sizeof(float));
    PURR_REQUIRE(big != NULL);
    const uint64_t id4 = start_scale_list(queue, scale_worker, big, huge, 4.0f, 0u, NULL);
    PURR_REQUIRE(id4 != 0u);
    purr_embed_work_end(queue, id4);
    PURR_CHECK(purr_embed_work_result(queue, id4, NULL, NULL) == PURR_EMBED_WORK_UNKNOWN);
    purr_embed_workers_frame(queue);

    free(big);
    free(src);
    purr_embed_destroy(queue);
}
