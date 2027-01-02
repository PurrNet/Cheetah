// objects_own_given.purr built for another program (EMBED), and that program's part: it follows the objects with a field of
// their own kind through the frame's packet, and writes some
#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

typedef struct plain_node { int32_t kind, value; purr_list next, ends[2], near; purr_map named; } plain_node;
typedef struct plain_link { int32_t value, pad; purr_list next; } plain_link;
typedef struct plain_sea { int32_t depth, pad; purr_list shore; } plain_sea;
typedef struct plain_land { purr_text name; purr_list sea; } plain_land;
typedef struct plain_road { purr_list from, to, sign; } plain_road;
typedef struct plain_graph { purr_list head, tail, ring, none; plain_road road; purr_list all, maybe, far, sea; int32_t ticks, pad; } plain_graph;

static purr_world w;
static purr_local l;
static purr_views views;
static purr_packet packet;
static plain_graph graph;
static uint32_t entry_count;
static const uint8_t *entries;

static uint32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) if (strcmp(purr_game_layout.types[i].name, name) == 0) return i;
    return UINT32_MAX;
}

static bool read_graph(void)
{
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &l, &views);
    purr_game_embed.view(&w, NULL, 1.0f, &l, 0u, &packet);
    uint32_t entities;
    memcpy(&entities, packet.bytes + 36, sizeof entities);
    bool found = false;
    for (uint32_t at = 48u + entities * 32u; (at = (at + 7u) & ~7u) + 24u <= packet.size;) {
        uint32_t head[6];
        memcpy(head, packet.bytes + at, sizeof head);
        if (head[0] == PURR_PACKET_SINGLETON && head[1] == type_named("Graph")) {
            if (head[3] != sizeof graph) return false;
            memcpy(&graph, packet.bytes + at + 24, sizeof graph);
            found = true;
        } else if (head[0] == PURR_PACKET_STRINGS) {
            entry_count = head[2];
            entries = packet.bytes + at + 24;
        }
        at += 24u + head[4];
    }
    return found;
}

// Where among the packet's entries what a field holds is, whether or not it's there again
static uint32_t place(const purr_handle handle) { return (uint32_t)handle & ~PURR_PACKET_AGAIN; }

static const uint8_t *held(const purr_handle handle, uint32_t *size)
{
    uint32_t entry[2] = {0};
    *size = 0;
    PURR_CHECK(((uint32_t)handle & PURR_PACKET_AGAIN ? 1u : 0u) == (handle >> 32 ? 1u : 0u)); // Which it is of the value's, only then
    PURR_CHECK(place(handle) && place(handle) <= entry_count);
    if (!place(handle) || place(handle) > entry_count) return entries;
    memcpy(entry, entries + (place(handle) - 1u) * 8u, sizeof entry);
    *size = entry[1];
    return entries + entry_count * 8u + entry[0];
}

static plain_node node_of(const purr_list one)
{
    uint32_t size;
    plain_node node = {0};
    const uint8_t *const at = held(one.at, &size);
    PURR_CHECK(size == sizeof node);
    if (size == sizeof node) memcpy(&node, at, sizeof node);
    return node;
}

static plain_link link_of(const purr_list one)
{
    uint32_t size;
    plain_link link = {0};
    const uint8_t *const at = held(one.at, &size);
    PURR_CHECK(size == sizeof link);
    if (size == sizeof link) memcpy(&link, at, sizeof link);
    return link;
}

static void check_ring(const int32_t tick)
{
    const int32_t of[3] = {10, 11, 12 + tick / 4};
    purr_list four[4];
    uint32_t size;
    const uint8_t *at = held(graph.all.at, &size);
    PURR_REQUIRE(size == sizeof four);
    memcpy(four, at, sizeof four);
    PURR_CHECK(!four[3].at); // None in a list
    PURR_CHECK(place(graph.ring.at) == place(four[0].at) && place(graph.road.from.at) == place(four[0].at) && place(graph.road.to.at) == place(four[0].at));
    for (int i = 0; i < 3; i++) {
        const plain_node node = node_of(four[i]);
        PURR_CHECK(node.kind == 1 && node.value == of[i] && place(node.next.at) == place(four[(i + 1) % 3].at));
        PURR_CHECK(!node.ends[0].at && place(node.ends[1].at) == place(four[i].at));
        purr_list near[3];
        at = held(node.near.at, &size);
        PURR_REQUIRE(size == sizeof near);
        memcpy(near, at, sizeof near);
        for (int k = 0; k < 3; k++) PURR_CHECK(place(near[k].at) == place(four[k].at));
        purr_list named;
        at = held(node.named.entries.at, &size); // {count, 0}, its key, and what it holds: itself
        PURR_REQUIRE(size == 16u + sizeof named);
        memcpy(&named, at + 16, sizeof named);
        PURR_CHECK(place(named.at) == place(four[i].at));
    }
}

PURR_TEST(objects_own_given_once)
{
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    for (int32_t tick = 1; tick < 10; tick++) {
        PURR_REQUIRE(read_graph());
        PURR_CHECK(graph.ticks == tick && !graph.none.at);
        check_ring(tick);
        const plain_node one = node_of(graph.head), two = node_of(one.next), three = node_of(two.next);
        PURR_CHECK(one.value == 1 && two.value == 2 && three.value == 3 + tick / 6 && three.kind == 2 && !three.next.at && !three.near.at);
        PURR_CHECK(place(graph.tail.at) == place(two.next.at) && (uint32_t)graph.tail.at & PURR_PACKET_AGAIN); // The last, and that one
        PURR_CHECK(tick % 2 ? graph.maybe.at && link_of(graph.maybe).value == 50 : !graph.maybe.at);
        plain_sea sea = {0};
        plain_land land = {0};
        uint32_t size;
        const uint8_t *at = held(graph.sea.at, &size);
        PURR_REQUIRE(size == sizeof sea);
        memcpy(&sea, at, sizeof sea);
        at = held(sea.shore.at, &size);
        PURR_REQUIRE(size == sizeof land);
        memcpy(&land, at, sizeof land);
        PURR_CHECK(sea.depth == 5 && place(land.sea.at) == place(graph.sea.at));
        at = held(land.name.at, &size);
        PURR_CHECK(size == 4u && memcmp(at, "Port", 4) == 0);
        int32_t far = 0;
        for (plain_link link = link_of(graph.far); link.value == far && link.next.at; far++) link = link_of(link.next);
        PURR_CHECK(far == 100000);
        purr_world_tick(&w);
    }
    purr_packet_free(&packet);
    purr_local_free(&l);
    purr_world_free(&w);
}

// What the description of its types says of one: a list, of one
PURR_TEST(objects_own_given_described)
{
    const purr_embed_shape *node = NULL, *list = NULL, *link = NULL;
    for (uint32_t i = 0; i < purr_game_embed.shapes.count; i++) {
        const purr_embed_shape *const s = &purr_game_embed.shapes.items[i];
        if (s->kind != PURR_SHAPE_LIST) continue;
        if (strcmp(s->type, "Node?") == 0) node = s;
        else if (strcmp(s->type, "List<Node>") == 0) list = s;
        else if (strcmp(s->type, "Link?") == 0) link = s;
    }
    PURR_REQUIRE(node && list && link);
    PURR_CHECK(node->count == 1u && node->size == 8u && purr_game_embed.shapes.items[node->item].size == sizeof(plain_node));
    PURR_CHECK(list->count == 0u && &purr_game_embed.shapes.items[list->item] == node);
    PURR_CHECK(link->count == 1u && purr_game_embed.shapes.items[link->item].kind == PURR_SHAPE_STRUCT);
}

// What's printed of them, where two machines' matches differ: what a field has, and of what's in it again that it's not read
PURR_TEST(objects_own_given_printed)
{
    static purr_packet nothing;
    static purr_writer said = {.grows = true};
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    PURR_REQUIRE(read_graph());
    purr_packet_begin(&nothing);
    purr_packet_end(&nothing, 0, false, 0, 0, 1.0f, 0);
    const char *const fields[] = {"Graph.tail", "Graph.none", "Graph.ring", "Graph.far"};
    for (uint32_t i = 0; i < sizeof fields / sizeof *fields; i++)
        PURR_CHECK(purr_inspect_get(purr_game_embed.layout, &purr_game_embed.shapes, &packet, &nothing, fields[i], "", &said));
    purr_write_u8(&said, 0);
    const char *const text = (const char *)said.data;
    PURR_CHECK(strstr(text, "{\"tail\":{\"kind\":2,\"value\":3,\"next\":null,\"ends\":[null,null],\"near\":[],\"named\":{}}}"));
    PURR_CHECK(strstr(text, "{\"none\":null}"));
    PURR_CHECK(strstr(text, "{\"ring\":{\"kind\":1,\"value\":10,\"next\":{\"kind\":1,\"value\":11,\"next\":{\"kind\":1,\"value\":12,\"next\":{\"unread\":\"Node?\",\"bytes\":72}"));
    PURR_CHECK(strstr(text, "{\"far\":{\"value\":0,\"next\":{\"value\":1,\"next\":{\"value\":2,"));
    purr_packet_free(&packet);
    purr_packet_free(&nothing);
    free(said.data);
    purr_local_free(&l);
    purr_world_free(&w);
}

// What that program writes: into the object that's there, one of its own where there's none, none, and what it leaves
PURR_TEST(objects_own_given_written)
{
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    const int32_t type = (int32_t)type_named("Graph");
    struct { purr_list one; uint32_t count, entries[4]; plain_node nodes[2]; } said;
    memset(&said, 0, sizeof said);
    said.one.at = 1;
    said.count = 2;
    said.entries[1] = said.entries[2] = said.entries[3] = sizeof(plain_node);
    said.nodes[0] = (plain_node){.kind = 1, .value = 7, .next = {2}};
    said.nodes[1] = (plain_node){.kind = 2, .value = 8};
    uint8_t bytes[sizeof said];
    const uint32_t head = (uint32_t)(sizeof said.one + sizeof said.count + sizeof said.entries), size = head + (uint32_t)sizeof said.nodes;
    memcpy(bytes, &said, head);
    memcpy(bytes + head, said.nodes, sizeof said.nodes);
    PURR_CHECK(purr_game_embed.write_match_field(&w, type, (uint32_t)offsetof(plain_graph, head), 0, 0, bytes, size));
    PURR_CHECK(purr_game_embed.write_match_field(&w, type, (uint32_t)offsetof(plain_graph, none), 0, 0, bytes, size));
    PURR_REQUIRE(read_graph());
    const plain_node one = node_of(graph.head), two = node_of(one.next), other = node_of(graph.none);
    PURR_CHECK(one.value == 7 && two.value == 8 && two.kind == 2 && !two.next.at);
    PURR_CHECK(other.value == 7 && node_of(other.next).value == 8 && place(other.next.at) != place(one.next.at));
    PURR_CHECK(node_of(graph.tail).value == 3); // It had the third, whose place nothing comes to from the first any more

    // None where one was, and where that's said, the field as it is
    const struct { purr_list one; uint32_t count; } none = {{0}, 0};
    PURR_CHECK(purr_game_embed.write_match_field(&w, type, (uint32_t)offsetof(plain_graph, none), 0, 0, &none, 12u));
    const struct { purr_list one; uint32_t count; } keep = {{0xFFFFFFFFu}, 0};
    PURR_CHECK(purr_game_embed.write_match_field(&w, type, (uint32_t)offsetof(plain_graph, head), 0, 0, &keep, 12u));
    PURR_REQUIRE(read_graph());
    PURR_CHECK(!graph.none.at && node_of(graph.head).value == 7 && node_of(node_of(graph.head).next).value == 8);

    // What says it holds itself isn't taken
    const uint32_t again = PURR_PACKET_AGAIN | 1u;
    memcpy(bytes + head + offsetof(plain_node, next), &again, sizeof again);
    memcpy(bytes + head + offsetof(plain_node, value), &(int32_t){71}, 4);
    PURR_CHECK(!purr_game_embed.write_match_field(&w, type, (uint32_t)offsetof(plain_graph, head), 0, 0, bytes, size));
    PURR_REQUIRE(read_graph());
    PURR_CHECK(node_of(graph.head).value == 7);
    purr_packet_free(&packet);
    purr_local_free(&l);
    purr_world_free(&w);
}
