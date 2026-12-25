// What the frame differ (purr/embed_view.h) costs a host: 10,000 entities with four components, a packet a tick, each
// component's changed rows gone through; beside it what the list of who came, went and moved costs that is made of it
// (purr/embed_shown.h), with no row read; then 10,000 of one with a text, a list of text and a map of it, which are
// compared by what they say. Prints the median and p95 in microseconds a packet of each case.
//
//     cmake --build --preset release --target purr_perf_view_diff && build/release/bin/purr_perf_view_diff

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/embed_game.h"
#include "purr/embed_shown.h"
#include "purr/embed_view.h"
#include "purr/time.h"

enum { ENTITIES = 10000, PACKETS = 240, WARM = 30, COMPONENTS = 4 };

typedef enum scene { STANDING, WALKING, ONE_LEAVES, ONE_COMES, ONE_OF_EACH, ONE_CHANGES_PLACE, A_HUNDRED_LEAVE_AND_COME, SCENES } scene;

static const char *const names[SCENES] = {"nothing changes",         "every entity moves",       "one leaves",
                                          "one comes",               "one leaves and one comes", "one goes to the last place",
                                          "100 leave and 100 come"};

typedef struct entity {
    uint64_t birth;
} entity;

static entity entities[ENTITIES + WARM + PACKETS];

static int by_time(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void take_out(uint32_t *count, const uint32_t at)
{
    memmove(&entities[at], &entities[at + 1u], (size_t)(*count - at - 1u) * sizeof *entities);
    (*count)--;
}

// What the differ's way says of a packet, gone through
static uint32_t differ(purr_view_diff *diff, const purr_view_packet *packet)
{
    uint32_t sum = 0;
    if (!purr_view_diff_update(diff, packet)) exit(1);
    for (uint32_t c = 0; c < COMPONENTS; c++) {
        purr_view_row_iter it;
        purr_view_row_delta row;
        purr_view_diff_rows_begin(&it, diff, PURR_PACKET_COMPONENT, c);
        while (purr_view_diff_rows_next(&it, &row)) sum += row.entity_row;
    }
    return sum;
}

// ...and the shared list's, as a host that shows each entity by its second component, whose first four bytes are what
// scene it was made from
static uint32_t list(purr_shown *shown, const purr_view_schema *schema, const purr_view_packet *packet)
{
    uint32_t sum = 0;
    purr_shown_changes changes;
    if (!purr_shown_changes_of(shown, schema, packet, &changes)) exit(1);
    for (uint32_t i = 0; i < changes.gone_count; i++) sum += changes.gone[i];
    for (uint32_t i = 0; i < changes.came_count; i++) purr_shown_hold(shown, changes.came[i]);
    for (uint32_t i = 0; i < changes.moved_count; i++) sum += changes.shown[changes.moved[i]].row;
    return sum;
}

static purr_view_schema *made_schema(void)
{
    char json[2048];
    size_t at = (size_t)snprintf(json, sizeof json, "{\"abi\":%u,\"hash\":\"%016x\",\"typesHash\":\"%016x\",\"game\":\"Perf\",\"tickRate\":60,\"types\":[", (unsigned)PURR_SCHEMA_ABI, 0x3333, 0x3333);
    static const char *const types[COMPONENTS] = {"Transform", "Source", "Third", "Fourth"};
    for (int c = 0; c < COMPONENTS; c++) {
        at += (size_t)snprintf(json + at, sizeof json - at,
                               "%s{\"name\":\"%s\",\"kind\":\"component\",\"size\":16,\"local\":-1,\"fields\":[{\"name\":\"p\",\"type\":\"float4\","
                               "\"kind\":\"float\",\"dim\":4,\"ref\":-1,\"offset\":0,\"size\":16,\"element\":0,\"shape\":0}]}",
                               c ? "," : "", types[c]);
    }
    at += (size_t)snprintf(json + at, sizeof json - at,
                           "],\"enums\":[],\"components\":[0,1,2,3],\"singletons\":[],\"commands\":[],\"events\":[],\"prefabs\":[],\"scenes\":[],\"shapes\":["
                           "{\"type\":\"float4\",\"kind\":\"float\",\"dim\":4,\"size\":16,\"count\":0,\"ref\":-1,\"item\":-1,\"value\":-1}]}");
    char why[256] = "";
    purr_view_schema *schema = purr_view_schema_parse(json, at, why, sizeof why);
    if (!schema) {
        printf("%s\n", why);
        exit(1);
    }
    return schema;
}

static double run(const scene what, const bool listed, double *p95)
{
    static double took[PACKETS];
    uint32_t count = ENTITIES, sum = 0;
    uint64_t birth = 1;
    for (uint32_t i = 0; i < count; i++) entities[i] = (entity){birth++};
    purr_packet raw = {0};
    purr_view_diff *diff = purr_view_diff_create(NULL);
    purr_view_schema *schema = made_schema();
    purr_shown *shown = purr_shown_new();
    const purr_shown_class classes[2] = {{.type = 0, .part = true}, {.type = 1, .as_size = 4}};
    if (!diff || !shown || !purr_shown_follow(shown, schema, classes, 2, PURR_SHOWN_PLACES)) exit(1);
    for (uint32_t n = 0; n < WARM + PACKETS; n++) {
        const uint32_t tick = n + 2u;
        const uint32_t times = what == A_HUNDRED_LEAVE_AND_COME ? 100u : 1u;
        for (uint32_t i = 0; n > 0u && i < times; i++) {
            if (what == ONE_LEAVES || what == ONE_OF_EACH || what == A_HUNDRED_LEAVE_AND_COME) {
                take_out(&count, (i * 97u + n * 31u) % count);
            }
            if (what == ONE_COMES || what == ONE_OF_EACH || what == A_HUNDRED_LEAVE_AND_COME) {
                entities[count++] = (entity){birth++};
            }
            if (what == ONE_CHANGES_PLACE) {
                const uint32_t at = (n * 31u) % count;
                const entity e = entities[at];
                take_out(&count, at);
                entities[count++] = e;
            }
        }
        purr_packet_begin(&raw);
        uint8_t *at = purr_packet_entity_rows(&raw, count);
        for (uint32_t i = 0; i < count; i++, at += PURR_PACKET_ENTITY) {
            const uint32_t rest[4] = {0u, PURR_PACKET_NONE, PURR_PACKET_NONE, 0u};
            const uint64_t key[2] = {entities[i].birth, 7u};
            memcpy(at, key, sizeof key);
            memcpy(at + sizeof key, rest, sizeof rest);
        }
        for (uint32_t c = 0; c < COMPONENTS; c++) {
            uint32_t *rows = NULL;
            uint8_t *values = purr_packet_section(&raw, PURR_PACKET_COMPONENT, c, count, 16u, &rows);
            for (uint32_t i = 0; i < count; i++) {
                const float moved = c == 0u && what == WALKING ? (float)n : 0.0f;
                const float value[4] = {(float)entities[i].birth + moved, 1.0f, 2.0f, 3.0f};
                rows[i] = i;
                memcpy(values + (size_t)i * 16u, value, sizeof value);
            }
        }
        purr_packet_end(&raw, UINT64_C(0x3333), true, tick, tick, 0.0f, count);
        purr_view_packet packet;
        if (!purr_view_packet_open(&packet, raw.bytes, raw.size, NULL, 0)) exit(1);

        const uint64_t start = purr_time_now_ns();
        sum += listed ? list(shown, schema, &packet) : differ(diff, &packet);
        if (n >= WARM) took[n - WARM] = (double)(purr_time_now_ns() - start) / 1000.0;
    }
    purr_shown_free(shown);
    purr_view_schema_free(schema);
    purr_view_diff_free(diff);
    purr_packet_free(&raw);
    if (sum == 1u) printf("\n"); // Read, so the loop stays
    qsort(took, PACKETS, sizeof *took, by_time);
    *p95 = took[PACKETS * 95 / 100];
    return took[PACKETS / 2];
}

// `string name; List<string> words; Map<int, string> titles;`
enum { NAMED = 48, KEYS = 2 };

typedef enum said { SAME_PLACES, OTHER_PLACES, ONE_NAME, EVERY_NAME, SAIDS } said;

static const char *const saids[SAIDS] = {"text stays where it is", "...and moves in STRINGS", "one name changes", "every name changes"};

#define FIELD(name, type, kind, offset, size, element, shape) \
    "{\"name\":\"" name "\",\"type\":\"" type "\",\"kind\":\"" kind "\",\"dim\":1,\"ref\":-1,\"offset\":" offset ",\"size\":" size \
    ",\"element\":" element ",\"shape\":" shape "}"
#define SHAPE(type, kind, dim, size, item, value) \
    "{\"type\":\"" type "\",\"kind\":\"" kind "\",\"dim\":" dim ",\"size\":" size ",\"count\":0,\"ref\":-1,\"item\":" item ",\"value\":" value "}"

static purr_view_schema *named_schema(void)
{
    char json[2048], why[256] = "";
    const int size = snprintf(json, sizeof json,
        "{\"abi\":%u,\"hash\":\"3333\",\"typesHash\":\"3333\",\"game\":\"perf\",\"types\":[{\"name\":\"Named\",\"kind\":\"component\",\"size\":48,"
        "\"local\":-1,\"fields\":[" FIELD("name", "string", "text", "0", "8", "0", "1") "," FIELD("words", "List<string>", "list", "8", "8", "8", "2")
        "," FIELD("titles", "Map<int, string>", "map", "16", "32", "0", "3") "]}],\"shapes\":[" SHAPE("int", "int", "1", "4", "-1", "-1") ","
        SHAPE("string", "text", "0", "8", "-1", "-1") "," SHAPE("List<string>", "list", "0", "8", "1", "-1") ","
        SHAPE("Map<int, string>", "map", "0", "32", "0", "1") "]}", (unsigned)PURR_SCHEMA_ABI);
    purr_view_schema *schema = purr_view_schema_parse(json, (uint32_t)size, why, sizeof why);
    if (!schema) {
        printf("the schema: %s\n", why);
        exit(1);
    }
    return schema;
}

static uint32_t text_of(purr_packet *raw, const char *what, const uint32_t i, const uint32_t n)
{
    char text[48];
    return purr_packet_text(raw, text, (uint32_t)snprintf(text, sizeof text, "%s %u of round %u", what, (unsigned)i, (unsigned)n));
}

static double run_named(const purr_view_schema *schema, const said what, double *p95)
{
    static double took[PACKETS];
    purr_packet raw = {0};
    purr_view_diff *diff = purr_view_diff_create(schema);
    if (!diff) exit(1);
    for (uint32_t n = 0; n < WARM + PACKETS; n++) {
        purr_packet_begin(&raw);
        uint8_t *at = purr_packet_entity_rows(&raw, ENTITIES);
        for (uint32_t i = 0; i < ENTITIES; i++, at += PURR_PACKET_ENTITY) {
            const uint32_t rest[4] = {0u, PURR_PACKET_NONE, PURR_PACKET_NONE, 0u};
            const uint64_t key[2] = {i + 1u, 7u};
            memcpy(at, key, sizeof key);
            memcpy(at + sizeof key, rest, sizeof rest);
        }
        if (what == OTHER_PLACES && n % 2u) text_of(&raw, "an entry before them all", 0u, 0u);
        uint32_t *rows = NULL;
        uint8_t *value = purr_packet_section(&raw, PURR_PACKET_COMPONENT, 0u, ENTITIES, NAMED, &rows);
        for (uint32_t i = 0; i < ENTITIES; i++, value += NAMED) {
            const uint32_t name = text_of(&raw, "name", i, what == EVERY_NAME || (what == ONE_NAME && i == n) ? n : 0u);
            uint32_t words[2][2] = {{text_of(&raw, "word", i, 0u), 0u}, {text_of(&raw, "another", i, 0u), 0u}};
            uint32_t titles[2 + KEYS + KEYS * 2] = {KEYS, 0u, i, i + 1u, text_of(&raw, "title", i, 0u), 0u, text_of(&raw, "honour", i, 0u), 0u};
            const uint32_t list = purr_packet_text(&raw, words, sizeof words), map = purr_packet_text(&raw, titles, sizeof titles);
            rows[i] = i;
            memset(value, 0, NAMED);
            memcpy(value, &name, sizeof name);
            memcpy(value + 8, &list, sizeof list);
            memcpy(value + 16, &map, sizeof map);
        }
        purr_packet_end(&raw, UINT64_C(0x3333), true, n + 2u, n + 2u, 0.0f, ENTITIES);
        purr_view_packet packet;
        if (!purr_view_packet_open(&packet, raw.bytes, raw.size, NULL, 0)) exit(1);

        const uint64_t start = purr_time_now_ns();
        if (!purr_view_diff_update(diff, &packet)) exit(1);
        uint32_t changed = 0;
        purr_view_row_iter it;
        purr_view_row_delta row;
        purr_view_diff_rows_begin(&it, diff, PURR_PACKET_COMPONENT, 0u);
        while (purr_view_diff_rows_next(&it, &row)) changed++;
        if (n >= WARM) took[n - WARM] = (double)(purr_time_now_ns() - start) / 1000.0;
        const uint32_t expected = n == 0u || what == EVERY_NAME ? ENTITIES : what == ONE_NAME ? (n == 1u ? 1u : 2u) : 0u;
        if (changed != expected) {
            printf("%s: %u rows changed in packet %u, not %u\n", saids[what], (unsigned)changed, (unsigned)n, (unsigned)expected);
            exit(1);
        }
    }
    purr_view_diff_free(diff);
    purr_packet_free(&raw);
    qsort(took, PACKETS, sizeof *took, by_time);
    *p95 = took[PACKETS * 95 / 100];
    return took[PACKETS / 2];
}

int main(void)
{
    printf("%-28s %10s %10s %14s %10s\n", "10,000 entities, us a packet", "differ", "p95", "shown list", "p95");
    for (int s = 0; s < SCENES; s++) {
        double p95 = 0.0, list_p95 = 0.0;
        const double median = run((scene)s, false, &p95), list_median = run((scene)s, true, &list_p95);
        printf("%-28s %10.1f %10.1f %14.1f %10.1f\n", names[s], median, p95, list_median, list_p95);
    }
    purr_view_schema *schema = named_schema();
    for (int s = 0; s < SAIDS; s++) {
        double p95 = 0.0;
        const double median = run_named(schema, (said)s, &p95);
        printf("%-28s %10.1f %10.1f\n", saids[s], median, p95);
    }
    purr_view_schema_free(schema);
    return 0;
}
