// objects_ring_given.purr built for another program (EMBED), and that program's part: it follows the objects that hold
// themselves through the frame's packet, and writes one that doesn't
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

typedef struct plain_node { int32_t value, pad; purr_list next; purr_map named; } plain_node;
typedef struct plain_road { plain_node from; purr_list marks; } plain_road;
typedef struct plain_graph { purr_list nodes; plain_node first; purr_map roads; plain_node tree, deep, far; int32_t ticks, pad; } plain_graph;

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
    uint32_t entry[2];
    PURR_CHECK(place(handle) && place(handle) <= entry_count);
    PURR_CHECK(((uint32_t)handle & PURR_PACKET_AGAIN ? 1u : 0u) == (handle >> 32 ? 1u : 0u)); // Which it is of the value's, only then
    memcpy(entry, entries + (place(handle) - 1u) * 8u, sizeof entry);
    *size = entry[1];
    return entries + entry_count * 8u + entry[0];
}

static plain_node node_in(const purr_list list, const int32_t count, const int32_t i)
{
    uint32_t size;
    plain_node node = {0};
    const uint8_t *const at = held(list.at, &size);
    PURR_CHECK(size == (uint32_t)count * sizeof node);
    if (size >= (uint32_t)(i + 1) * sizeof node) memcpy(&node, at + (size_t)i * sizeof node, sizeof node);
    return node;
}

// A node that has all four, each with the lists it has in `all`: of the same field, as each says what it has anew
static void check_ring(const plain_node *node, const int32_t value, const int32_t of[4], const purr_list all)
{
    PURR_CHECK(node->value == value);
    for (int i = 0; i < 4; i++) {
        const plain_node other = node_in(node->next, 4, i), listed = node_in(all, 4, i);
        PURR_CHECK(other.value == of[i] && place(other.next.at) == place(listed.next.at));
        PURR_CHECK(place(other.named.entries.at) == place(listed.named.entries.at));
        PURR_CHECK(node_in(other.next, 4, 3 - i).value == of[3 - i]);
    }
}

PURR_TEST(objects_ring_given_once)
{
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    for (int tick = 1; tick < 10; tick++) {
        PURR_REQUIRE(read_graph());
        const int32_t of[4] = {1, 2, 3 + tick / 4, 4};
        check_ring(&graph.first, 1, of, graph.first.next);
        for (int i = 0; i < 4; i++) {
            const plain_node node = node_in(graph.nodes, 4, i);
            check_ring(&node, of[i], of, graph.nodes);
            uint32_t size;
            const uint8_t *at = held(node.named.entries.at, &size); // {count, 0}, its key, and what it holds: itself
            plain_node same;
            PURR_REQUIRE(size == 16u + sizeof same);
            memcpy(&same, at + 16, sizeof same);
            PURR_CHECK(same.value == of[i] && place(same.named.entries.at) == place(node.named.entries.at));
            plain_road roads[4];
            at = held(graph.roads.entries.at, &size); // Its four keys side by side, then its values
            PURR_REQUIRE(size == 24u + sizeof roads);
            memcpy(roads, at + 24, sizeof roads);
            check_ring(&roads[i].from, of[i], of, roads[0].from.next);
        }
        // A tree is said as it is, none of it again
        const plain_node branch = node_in(graph.tree.next, 2, 0), leaf = node_in(branch.next, 1, 0);
        PURR_CHECK(graph.tree.value == 100 && branch.value == 101 && leaf.value == 102 && node_in(graph.tree.next, 2, 1).value == 103);
        PURR_CHECK(!leaf.next.at && !((graph.tree.next.at | branch.next.at) & PURR_PACKET_AGAIN));
        // ...and what has one list in many places isn't said as often
        plain_node deep = graph.deep;
        for (int i = 0; i < 40; i++) {
            const plain_node one = node_in(deep.next, 2, 0), two = node_in(deep.next, 2, 1);
            PURR_CHECK(one.value == i + 1 && two.value == i + 1 && place(one.next.at) == place(two.next.at));
            deep = one;
        }
        PURR_CHECK(!deep.next.at && entry_count < 50120u);
        int32_t far = 0;
        for (plain_node one = graph.far; one.value == far && one.next.at; far++) one = node_in(one.next, 1, 0);
        PURR_CHECK(far == 50000);
        purr_world_tick(&w);
    }
    purr_packet_free(&packet);
    purr_local_free(&l);
    purr_world_free(&w);
}

// What's printed of them, where two machines' matches differ: each once, and of one that's there again that it's not read
PURR_TEST(objects_ring_given_printed)
{
    static purr_packet nothing;
    static purr_writer said = {.grows = true};
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    PURR_REQUIRE(read_graph());
    purr_packet_begin(&nothing);
    purr_packet_end(&nothing, 0, false, 0, 0, 1.0f, 0);
    PURR_CHECK(purr_inspect_get(purr_game_embed.layout, &purr_game_embed.shapes, &packet, &nothing, "Graph.tree", "", &said));
    PURR_CHECK(purr_inspect_get(purr_game_embed.layout, &purr_game_embed.shapes, &packet, &nothing, "Graph.first", "", &said));
    purr_write_u8(&said, 0);
    const char *const text = (const char *)said.data;
    PURR_CHECK(strstr(text, "{\"tree\":{\"value\":100,\"next\":[{\"value\":101,\"next\":[{\"value\":102,\"next\":[],\"named\":{}}],\"named\":{}},"
                            "{\"value\":103,\"next\":[],\"named\":{}}],\"named\":{}}}"));
    PURR_CHECK(strstr(text, "{\"first\":{\"value\":1,\"next\":[{\"value\":1,\"next\":{\"unread\":\"List<Node>\",\"bytes\":192},\"named\":"));
    purr_packet_free(&packet);
    purr_packet_free(&nothing);
    free(said.data);
    purr_local_free(&l);
    purr_world_free(&w);
}

// What that program writes is a value, which holds nothing it's in: what says it does isn't taken
PURR_TEST(objects_ring_given_written)
{
    purr_world_init(&w, 1.0f / 30.0f);
    purr_local_init(&l);
    purr_world_tick(&w);
    struct { plain_node tree; uint32_t count, entries[4]; plain_node next[2], under[1]; } said;
    memset(&said, 0, sizeof said);
    said.tree.value = 7;
    said.tree.next.at = 1;
    said.count = 2;
    said.entries[1] = sizeof said.next;
    said.entries[2] = sizeof said.next;
    said.entries[3] = sizeof said.under;
    said.next[0].value = 8;
    said.next[0].next.at = 2;
    said.next[1].value = 9;
    said.under[0].value = 10;
    uint8_t bytes[sizeof said];
    const uint32_t head = (uint32_t)(sizeof said.tree + sizeof said.count + sizeof said.entries), rest = (uint32_t)(sizeof said.next + sizeof said.under);
    memcpy(bytes, &said, head);
    memcpy(bytes + head, said.next, rest);
    const uint32_t offset = (uint32_t)offsetof(plain_graph, tree);
    const int32_t type = (int32_t)type_named("Graph");
    PURR_CHECK(purr_game_embed.write_match_field(&w, type, offset, 0, 0, bytes, head + rest));
    PURR_REQUIRE(read_graph());
    plain_node branch = node_in(graph.tree.next, 2, 0);
    PURR_CHECK(graph.tree.value == 7 && branch.value == 8 && node_in(graph.tree.next, 2, 1).value == 9 && node_in(branch.next, 1, 0).value == 10);
    const uint32_t again = PURR_PACKET_AGAIN | 1u;
    memcpy(bytes + head + sizeof said.next + offsetof(plain_node, next), &again, sizeof again); // The last one's list: the first
    memcpy(bytes, &(int32_t){70}, 4);
    PURR_CHECK(!purr_game_embed.write_match_field(&w, type, offset, 0, 0, bytes, head + rest));
    PURR_REQUIRE(read_graph());
    PURR_CHECK(graph.tree.value == 7);
    purr_packet_free(&packet);
    purr_local_free(&l);
    purr_world_free(&w);
}
