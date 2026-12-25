// purr/embed_shown.h's block of bytes.

#include "purr/embed_shown.h"

#include <stdlib.h>

#define NONE PURR_PACKET_NONE

struct purr_step {
    purr_shown *shown;
    purr_view_schema *schema;
    purr_step_read *reads;
    purr_shown_class *classes; // Theirs
    uint32_t *types;           // Those of each number of `placed` side by side, scratch
    uint32_t count, flags;
    bool anew; // Nothing that was said holds: the next one says all of it

    uint8_t *bytes;
    uint32_t size, room;
    bool fits, strings; // `strings`: some value that's said has a text or a list
};

purr_step *purr_step_new(void)
{
    purr_step *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->shown = purr_shown_new();
    if (s->shown) return s;
    free(s);
    return NULL;
}

void purr_step_free(purr_step *s)
{
    if (!s) return;
    purr_shown_free(s->shown);
    purr_view_schema_free(s->schema);
    free(s->reads);
    free(s->classes);
    free(s->types);
    free(s->bytes);
    free(s);
}

bool purr_step_follow(purr_step *s, const char *schema, const uint32_t schema_size, const purr_step_read *reads, const uint32_t count,
                      const uint32_t flags)
{
    if (!s || !schema) return false;
    purr_view_schema *is = purr_view_schema_parse(schema, schema_size, NULL, 0);
    purr_step_read *kept = malloc((count ? count : 1) * sizeof *kept);
    uint32_t *types = malloc((count ? count : 1) * sizeof *types);
    purr_shown_class *classes = malloc((count ? count : 1) * sizeof *classes);
    bool ok = is && kept && types && classes;
    for (uint32_t i = 0; ok && i < count; i++) {
        kept[i] = reads[i];
        classes[i] = reads[i].is;
        const purr_view_type *type = purr_view_schema_type(is, reads[i].is.type);
        ok = type && reads[i].part_count <= PURR_STEP_PARTS;
        for (uint32_t k = 0; ok && k < reads[i].part_count; k++)
            ok = reads[i].parts[k].at <= type->size && reads[i].parts[k].size <= type->size - reads[i].parts[k].at && reads[i].parts[k].size % 4 == 0;
    }
    ok = ok && purr_shown_follow(s->shown, is, classes, count, flags);
    if (!ok) {
        purr_view_schema_free(is);
        free(kept);
        free(classes);
        free(types);
        return false;
    }
    s->anew = s->anew || !s->schema || (flags & PURR_SHOWN_ANEW);
    purr_view_schema_free(s->schema);
    free(s->reads);
    free(s->classes);
    free(s->types);
    s->schema = is;
    s->reads = kept;
    s->classes = classes;
    s->types = types;
    s->count = count;
    s->flags = flags & ~(uint32_t)PURR_SHOWN_ANEW;
    return true;
}

// Room for `size` bytes and up to the next multiple of 4, which are zeros: where it starts, by the block's start
static uint32_t grow(purr_step *s, const size_t size)
{
    const uint32_t at = s->size;
    const uint64_t need = (uint64_t)at + ((uint64_t)size + 3u) / 4u * 4u;
    if (!s->fits || need > UINT32_MAX / 2) {
        s->fits = false;
        return 0;
    }
    if (need > s->room) {
        const uint32_t room = (uint32_t)need + (uint32_t)need / 2 + 1024;
        uint8_t *bytes = realloc(s->bytes, room);
        if (!bytes) {
            s->fits = false;
            return 0;
        }
        s->bytes = bytes;
        s->room = room;
    }
    if (need > at) memset(s->bytes + need - 4, 0, 4);
    s->size = (uint32_t)need;
    return at;
}

static uint32_t put(purr_step *s, const void *bytes, const size_t size)
{
    const uint32_t at = grow(s, size);
    if (s->fits && size) memcpy(s->bytes + at, bytes, size);
    return at;
}

// A row's part, and whether any byte of it is another
static bool parts_changed(const purr_step_read *read, const uint8_t *value, const uint8_t *before)
{
    bool changed = !before;
    for (uint32_t i = 0; i < read->part_count && !changed; i++)
        changed = memcmp(value + read->parts[i].at, before + read->parts[i].at, read->parts[i].size) != 0;
    return changed;
}

static void put_fields(purr_step *s, const uint32_t at, const purr_view_type *type, const uint8_t *value, const uint8_t *before, const uint32_t stride)
{
    for (uint32_t field = 0; s->fits && field < type->field_count; field++) {
        uint32_t word;
        if (!purr_shown_field_changed(s->shown, s->schema, type->id, field, value, before, stride)) continue;
        memcpy(&word, s->bytes + at + field / 32 * 4, sizeof word);
        word |= 1u << field % 32;
        memcpy(s->bytes + at + field / 32 * 4, &word, sizeof word);
    }
}

// What one of the reads says, if anything: whether it does
static bool put_rows(purr_step *s, const uint32_t which)
{
    const purr_step_read *read = &s->reads[which];
    const purr_view_type *type = purr_view_schema_type(s->schema, read->is.type);
    const purr_view_type *of = type->owner_type >= 0 ? purr_view_schema_type(s->schema, (uint32_t)type->owner_type) : type;
    const bool parts = read->part_count && of && of->kind != PURR_VIEW_TYPE_SINGLETON;
    purr_step_rows rows = {.read = which, .fields = parts ? 0 : (type->field_count + 31) / 32};
    const uint32_t start = s->size;
    if (!read->is.part) return false; // What it shows by it is said with what comes
    if (of && of->kind == PURR_VIEW_TYPE_SINGLETON) {
        const uint8_t *before, *value = purr_shown_singleton(s->shown, type->id, &before, &rows.stride);
        const uint32_t slot = NONE;
        if (!value) return false;
        rows.count = 1;
        put(s, &rows, sizeof rows);
        put(s, &slot, sizeof slot);
        const uint32_t fields = grow(s, rows.fields * sizeof(uint32_t));
        if (!s->fits) return false;
        memset(s->bytes + fields, 0, rows.fields * sizeof(uint32_t));
        put_fields(s, fields, type, value, before, rows.stride);
        put(s, value, rows.stride);
        s->strings = s->strings || type->has_strings;
        return true;
    }

    purr_shown_values said;
    if (read->placed) {
        uint32_t before = 0;
        for (uint32_t i = 0; i < which; i++)
            if (s->reads[i].placed == read->placed) s->types[before++] = s->reads[i].is.type;
        s->types[before] = type->id;
        purr_shown_first_of(s->shown, s->types, before, &said);
    } else purr_shown_values_of(s->shown, type->id, &said);
    for (uint32_t i = 0; i < read->part_count; i++) rows.stride += read->parts[i].size;
    if (!parts) rows.stride = said.stride;
    for (uint32_t i = 0; i < said.count; i++) rows.count += !parts || parts_changed(read, said.values[i], said.before[i]);
    const uint32_t header = put(s, &rows, sizeof rows), slots = grow(s, rows.count * sizeof(uint32_t));
    const uint32_t fields = grow(s, (size_t)rows.count * rows.fields * sizeof(uint32_t)), values = grow(s, (size_t)rows.count * rows.stride);
    if (!s->fits) return false;
    memset(s->bytes + fields, 0, (size_t)rows.count * rows.fields * sizeof(uint32_t));
    uint32_t row = 0;
    for (uint32_t i = 0; i < said.count; i++) {
        const uint8_t *value = said.values[i];
        if (parts && !parts_changed(read, value, said.before[i])) continue;
        memcpy(s->bytes + slots + row * sizeof(uint32_t), &said.slots[i], sizeof(uint32_t));
        uint8_t *to = s->bytes + values + (size_t)row * rows.stride;
        for (uint32_t k = 0; k < read->part_count; k++) {
            memcpy(to, value + read->parts[k].at, read->parts[k].size);
            to += read->parts[k].size;
        }
        if (!parts) {
            memcpy(to, value, rows.stride);
            put_fields(s, fields + row * rows.fields * (uint32_t)sizeof(uint32_t), type, value, said.before[i], rows.stride);
        }
        row++;
    }
    const uint32_t *lost;
    rows.lost = purr_shown_lost(s->shown, type->id, &lost);
    put(s, lost, rows.lost * sizeof *lost);
    if (!s->fits) return false;
    memcpy(s->bytes + header, &rows, sizeof rows);
    s->strings = s->strings || (rows.count && !parts && type->has_strings);
    if (rows.count || rows.lost) return true;
    s->size = start;
    return false;
}

void purr_step_let_go(purr_step *s, const uint32_t slot)
{
    if (s) purr_shown_let_go(s->shown, slot);
}

const uint8_t *purr_step_take(purr_step *s, const uint8_t *view, const uint32_t view_size, uint32_t *size)
{
    purr_view_packet packet;
    purr_shown_changes now;
    *size = 0;
    if (!s || !s->schema || !purr_shown_open(s->shown, &packet, view, view_size, NULL, 0)) return NULL;
    if (s->anew && !purr_shown_follow(s->shown, s->schema, s->classes, s->count, s->flags | PURR_SHOWN_ANEW)) return NULL;
    if (packet.game_hash != s->schema->hash || !purr_shown_changes_of(s->shown, s->schema, &packet, &now)) return NULL;
    purr_step_header header = {
        .magic = PURR_STEP_MAGIC, .tick = packet.tick, .verified_tick = packet.verified_tick, .alpha = packet.alpha, .in_match = packet.in_match, .anew = s->anew,
        .gone_count = now.gone_count, .came_count = now.came_count, .owned_count = now.owned_count, .parented_count = now.parented_count,
    };
    s->size = 0;
    s->fits = true;
    s->strings = s->anew = false;
    put(s, &header, sizeof header);
    put(s, now.gone, now.gone_count * sizeof *now.gone);
    for (uint32_t i = 0; i < now.came_count; i++) {
        const uint32_t slot = now.came[i];
        const purr_shown_entity *is = &now.shown[slot];
        purr_step_came came = {.birth = is->birth, .lineage = is->lineage, .slot = slot, .read = is->class_index, .parent = now.parents[slot],
                               .root = now.roots[slot], .owner = is->owner, .mine = is->mine};
        memcpy(came.as, now.as[slot], sizeof came.as);
        put(s, &came, sizeof came);
        purr_shown_hold(s->shown, slot);
    }
    for (uint32_t i = 0; i < now.owned_count; i++) {
        const int32_t pair[2] = {(int32_t)now.owned[i], now.shown[now.owned[i]].owner};
        put(s, pair, sizeof pair);
    }
    for (uint32_t i = 0; i < now.parented_count; i++) {
        const uint32_t pair[2] = {now.parented[i], now.parents[now.parented[i]]};
        put(s, pair, sizeof pair);
    }
    for (uint32_t i = 0; i < s->count; i++) header.read_count += put_rows(s, i);

    // Its events are the packet's own, whose texts are the same as the values' (keep_shown)
    purr_view_event_iter each;
    purr_view_event_iter_begin(&each, &packet);
    for (purr_view_event event; purr_view_event_iter_next(&each, &event); header.event_count++) {
        const bool sent = event.target_birth || event.target_lineage;
        const purr_step_event is = {.birth = event.target_birth, .lineage = event.target_lineage, .type = event.type_id, .flags = event.flags,
                                    .tick = event.tick, .size = event.value_size,
                                    .slot = sent ? purr_shown_slot(s->shown, event.target_birth, event.target_lineage) : NONE};
        put(s, &is, sizeof is);
        put(s, event.value, event.value_size);
        const purr_view_type *type = purr_view_schema_type(s->schema, event.type_id);
        s->strings = s->strings || (type && type->has_strings);
    }
    if (s->strings && packet.has_strings) {
        header.strings_at = put(s, packet.bytes + packet.strings_body, packet.strings_bytes);
        header.strings_count = packet.strings_count;
    }
    if (!s->fits) {
        s->anew = true;
        return NULL;
    }
    header.size = *size = s->size;
    memcpy(s->bytes, &header, sizeof header);
    return s->bytes;
}
