// purr/embed_shown.h, a packet by its types and entities

#include "purr/embed_shown.h"

#include <stdlib.h>

void purr_view_index_free(purr_view_index *c)
{
    for (uint32_t i = 0; i < c->count; i++) free(c->all[i].places);
    free(c->all);
    free(c->entities);
    *c = (purr_view_index){.packet = c->packet};
}

bool purr_view_index_learn(purr_view_index *c, const uint32_t types)
{
    purr_view_index_free(c);
    c->all = calloc(types ? types : 1, sizeof *c->all);
    if (c->all) c->count = types;
    return c->all != NULL;
}

void purr_view_index_open(purr_view_index *c, const purr_view_packet *packet)
{
    c->packet++;
    c->of = packet;
    if (packet) purr_view_index_add(c, packet);
}

void purr_view_index_add(purr_view_index *c, const purr_view_packet *packet)
{
    purr_view_section_iter each;
    purr_view_section_iter_begin(&each, packet);
    for (purr_view_section s; purr_view_section_iter_next(&each, &s);) {
        const bool rows = s.kind == PURR_PACKET_COMPONENT || s.kind == PURR_PACKET_COMPONENT_LOCAL; // The latter's types are their own
        if (!rows || s.type_id >= c->count || !s.rows) continue;
        c->all[s.type_id].section = s;
        c->all[s.type_id].opened = c->packet;
    }
}

const purr_view_section *purr_view_index_section(const purr_view_index *c, const uint32_t type)
{
    return type < c->count && c->packet && c->all[type].opened == c->packet ? &c->all[type].section : NULL;
}

static uint32_t held(const purr_view_column *of, const uint32_t row)
{
    const uint32_t place = row < of->room ? of->places[row] : PURR_PACKET_NONE;
    return place < of->section.count && purr_view_row_at(of->section.rows, place) == row ? place : PURR_PACKET_NONE;
}

uint32_t purr_view_index_place(const purr_view_index *c, const uint32_t type, const uint32_t row)
{
    const purr_view_section *section = purr_view_index_section(c, type);
    if (!section || row >= section->entity_count) return PURR_PACKET_NONE;
    purr_view_column *of = &c->all[type];
    const uint32_t known = held(of, row);
    if (known != PURR_PACKET_NONE || of->looked == c->packet) return known;
    if (of->room < section->entity_count) {
        const uint32_t room = section->entity_count + section->entity_count / 2;
        uint32_t *places = realloc(of->places, room * sizeof *places);
        if (!places) { // The long way, then
            for (uint32_t i = 0; i < section->count; i++)
                if (purr_view_row_at(section->rows, i) == row) return i;
            return PURR_PACKET_NONE;
        }
        memset(places + of->room, 0xFF, (room - of->room) * sizeof *places);
        of->places = places;
        of->room = room;
    }
    for (uint32_t i = section->count; i-- > 0;) of->places[purr_view_row_at(section->rows, i)] = i;
    of->looked = c->packet;
    return held(of, row);
}

static uint32_t bucket(const purr_view_index *c, const uint64_t birth, const uint64_t lineage)
{
    const uint64_t h = (birth ^ lineage * UINT64_C(0xC2B2AE3D27D4EB4F)) * UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(h >> 32) & (c->buckets - 1);
}

static bool is_at(const purr_view_index *c, const uint32_t row, const uint64_t birth, const uint64_t lineage)
{
    purr_view_entity e;
    return purr_view_packet_entity(c->of, row, &e) && e.birth == birth && e.lineage == lineage && !(e.flags & PURR_VIEW_ENTITY_LOCAL);
}

static uint32_t named(const purr_view_index *c, const uint64_t birth, const uint64_t lineage)
{
    if (!c->buckets) return PURR_PACKET_NONE;
    for (uint32_t at = bucket(c, birth, lineage); c->entities[at]; at = (at + 1) & (c->buckets - 1))
        if (is_at(c, c->entities[at] - 1, birth, lineage)) return c->entities[at] - 1;
    return PURR_PACKET_NONE;
}

uint32_t purr_view_index_entity(purr_view_index *c, const uint64_t birth, const uint64_t lineage)
{
    if (!c->of) return PURR_PACKET_NONE;
    const uint32_t known = named(c, birth, lineage);
    if (known != PURR_PACKET_NONE || c->named == c->packet) return known;
    uint32_t buckets = c->buckets ? c->buckets : 64;
    while (buckets < UINT32_MAX / 2 && buckets < c->of->entity_count * 2) buckets *= 2;
    if (buckets != c->buckets) {
        uint32_t *entities = realloc(c->entities, buckets * sizeof *entities);
        if (!entities) { // The long way, then
            for (uint32_t row = 0; row < c->of->entity_count; row++)
                if (is_at(c, row, birth, lineage)) return row;
            return PURR_PACKET_NONE;
        }
        c->entities = entities;
        c->buckets = buckets;
    }
    memset(c->entities, 0, c->buckets * sizeof *c->entities);
    for (uint32_t row = 0; row < c->of->entity_count; row++) {
        purr_view_entity e;
        if (!purr_view_packet_entity(c->of, row, &e) || (e.flags & PURR_VIEW_ENTITY_LOCAL)) continue;
        uint32_t at = bucket(c, e.birth, e.lineage);
        while (c->entities[at]) at = (at + 1) & (c->buckets - 1);
        c->entities[at] = row + 1;
    }
    c->named = c->packet;
    return named(c, birth, lineage);
}
