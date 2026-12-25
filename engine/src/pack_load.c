// Loading a pack (see purr/pack.h): its region at the top of the scratch
// area's offsets, where every thread finds it (purr_pack_use), and its
// entries by name. The builder is pack.c.

#include "purr/pack.h"

#include <stdlib.h>
#include <float.h>
#include <string.h>

#include "purr/net.h"
#include "purr/page.h"
#include "purr/sha256.h"
#include "purr/skinned_data.h"
#include "asset_store.h"

#define OFFSET(at) purr_handle_offset(at)

// A tagged offset into the region.
static purr_handle tagged(const uint64_t offset)
{
    return purr_handle_of(PURR_IN_SCRATCH, PURR_PACK_BASE + offset);
}

uint64_t purr_pack_region_size;
purr_heap purr_pack_still;

// Only canonical blobs that passed full skinned-record validation are here.
// Ordinary packed byte lists do not establish this provenance.
typedef struct packed_skinned {
    purr_handle at;
    uint64_t end; // End of its header/payload span, or 0 once a geometry write overlaps it.
    uint64_t version;
    uint64_t identity;
    bool nonnegative_first_times;
} packed_skinned;

typedef struct skinned_span {
    uint64_t begin, end;
    uint32_t slot;
    uint64_t prefix_end;
} skinned_span;

static struct {
    uint8_t digest[32];
    uint8_t *region;
    uint8_t *given; // The file's bytes the region is in, where a reader gave them (purr_pack_give): what's freed
    uint64_t size;
    purr_pack_entry *entries;
    uint32_t entry_count;
    uint32_t epoch; // Counts the loads, so threads see a new one
    packed_skinned *skinned;
    uint32_t skinned_count, skinned_places;
    skinned_span *skinned_spans;
    uint32_t skinned_span_count;
} pack;

static PURR_THREAD_LOCAL uint32_t mapped_epoch;
// Never reset on unload: an offset reused by another load is a different proof.
static uint64_t skinned_proof_identity;
static uint64_t generation; // purr_pack_generation

#define NOWHERE UINT64_MAX // No place in the region

// A text block's bytes, or NULL with none for one that isn't whole in the region.
static const uint8_t *text_at(const uint8_t *region, const uint64_t size, const uint64_t offset, uint32_t *bytes)
{
    *bytes = 0;
    if (offset == NOWHERE || (uint64_t)offset + sizeof(purr_block) > size) return NULL;
    purr_block b;
    memcpy(&b, region + offset, sizeof b);
    if ((uint64_t)offset + sizeof b + b.a > size) return NULL;
    *bytes = b.a;
    return region + offset + sizeof b;
}

// Where a handle of the file's points in its region, or NOWHERE for one that points nowhere in it.
static uint64_t place_of(const purr_handle handle, const uint64_t size)
{
    const uint64_t offset = OFFSET(handle);
    return purr_handle_where(handle) == PURR_IN_SCRATCH && offset >= PURR_PACK_BASE && offset - PURR_PACK_BASE < size ? offset - PURR_PACK_BASE
                                                                                                         : NOWHERE;
}

// How many elements the list block at `offset` has, each `element` bytes, or 0 for one that isn't whole in the region.
static uint32_t count_at(const uint8_t *region, const uint64_t size, const uint64_t offset, const uint32_t element)
{
    if ((uint64_t)offset + sizeof(purr_block) > size) return 0;
    purr_block b;
    memcpy(&b, region + offset, sizeof b);
    return (uint64_t)offset + sizeof b + (uint64_t)b.a * element <= size ? b.a : 0;
}

// What a versioned list says after its elements: its version, an element's
// bytes, and 1 + where its levels of detail are (0 for none), 8 bytes each.
#define VERSIONED_TRAILER 24u

// A list block at `offset` that says what's in it after its elements (the
// builder's versioned_list: a mesh's vertices, or its indices): how many
// elements, of how many bytes each, and its version. False for a block that
// isn't one, or isn't whole in the region's `size` bytes.
static bool versioned_at(const uint8_t *region, const uint64_t size, const uint64_t offset, uint32_t *count, uint32_t *element,
                         uint64_t *version)
{
    if (offset == NOWHERE || (uint64_t)offset + sizeof(purr_block) > size) return false;
    purr_block b;
    memcpy(&b, region + offset, sizeof b);
    const uint64_t next = purr_block_next(&b);
    if (next < sizeof b || (b.b & PURR_LIST_CHUNKED) || next > size - offset || VERSIONED_TRAILER > size - offset - next) return false;
    uint64_t said[2];
    memcpy(version, region + offset + next, sizeof *version);
    memcpy(said, region + offset + next + sizeof *version, sizeof said);
    if (!*version || said[0] > UINT32_MAX || (uint64_t)b.a * said[0] > next - sizeof b) return false;
    *count = b.a;
    *element = (uint32_t)said[0];
    return true;
}

// Whether the two blocks a mesh names are a mesh's: its vertices' and its
// indices', each whole, the indices ints. *vertex gets a vertex's bytes.
static bool mesh_at(const uint8_t *region, const uint64_t size, const uint64_t vertices, const uint64_t indices, uint32_t *vertex,
                    uint32_t *count)
{
    uint32_t index_count, index_bytes;
    uint64_t version;
    return versioned_at(region, size, vertices, count, vertex, &version)
        && versioned_at(region, size, indices, &index_count, &index_bytes, &version) && index_bytes == sizeof(uint32_t);
}

// An entry of a map from text to meshes, as generated code lays it out.
typedef struct mesh_entry {
    int64_t live;
    purr_handle key;
    purr_mesh_lists value;
} mesh_entry;

// The lists and maps of meshes the entries name are read where the file has
// them, as their handles are the same bytes on every platform. A mesh in one
// whose blocks aren't whole is made an empty one, here, once: what reads a
// list's element takes its two lists as they are.
static void check_meshes(void)
{
    for (uint32_t i = 0; i < pack.entry_count; i++) {
        purr_pack_entry *e = &pack.entries[i];
        const bool list = e->kind == PURR_PACK_MESH_LIST;
        if (!list && e->kind != PURR_PACK_MESHES) continue;
        const uint32_t each = list ? (uint32_t)sizeof(purr_mesh_lists) : (uint32_t)sizeof(mesh_entry);
        const uint32_t count = count_at(pack.region, pack.size, e->offset, each);
        uint8_t *elements = pack.region + e->offset + sizeof(purr_block);
        for (uint32_t k = 0; k < count; k++) {
            purr_mesh_lists *m = list ? &((purr_mesh_lists *)(void *)elements)[k] : &((mesh_entry *)(void *)elements)[k].value;
            uint32_t vertex, vertices;
            if (!mesh_at(pack.region, pack.size, place_of(m->vertices.at, pack.size), place_of(m->indices.at, pack.size), &vertex,
                         &vertices)) {
                *m = (purr_mesh_lists){{0}, {0}};
            }
        }
        if (!count && e->offset < pack.size) { // A block that isn't whole: a list of none
            purr_block empty = {0};
            if ((uint64_t)e->offset + sizeof empty <= pack.size) {
                memcpy(&empty, pack.region + e->offset, sizeof empty);
                empty.a = 0;
                memcpy(pack.region + e->offset, &empty, sizeof empty);
            } else {
                e->offset = NOWHERE;
            }
        }
        if (list) e->size = count;
    }
}

typedef struct skinned_entry {
    int64_t live;
    purr_handle key;
    purr_skinned_lists value;
} skinned_entry;

_Static_assert(sizeof(skinned_entry) == 40u && offsetof(skinned_entry, key) == 8u && offsetof(skinned_entry, value) == 16u,
               "packed skinned map entries must match the generated map layout");

// Skinned records, byte data and map indices are flat immutable lists. Their
// block headers must agree with the storage, including the room and alignment.
static bool flat_in(const uint8_t *region, const uint64_t size, const uint64_t offset, const uint32_t element, uint32_t *count)
{
    *count = 0;
    if ((offset & 15u) || (uint64_t)offset + sizeof(purr_block) > size) return false;
    purr_block b;
    memcpy(&b, region + offset, sizeof b);
    if (b.a != b.b || b.a > INT32_MAX || (uint64_t)offset + sizeof b + (uint64_t)b.a * element > size) return false;
    *count = b.a;
    return true;
}

static bool flat_at(const uint64_t offset, const uint32_t element, uint32_t *count)
{
    return flat_in(pack.region, pack.size, offset, element, count);
}

static uint32_t skinned_place(const packed_skinned *slots, const uint32_t places, const purr_handle at)
{
    uint32_t i = (uint32_t)purr_hash_i((int32_t)(uint32_t)(at ^ at >> 32)) & (places - 1u);
    while (slots[i].at && slots[i].at != at) i = (i + 1u) & (places - 1u);
    return i;
}

static void note_skinned(const purr_list data)
{
    if (pack.skinned_places && pack.skinned[skinned_place(pack.skinned, pack.skinned_places, data.at)].at) return;
    if ((uint64_t)(pack.skinned_count + 1u) * 2u > pack.skinned_places) {
        const uint32_t places = pack.skinned_places ? pack.skinned_places * 2u : 8u;
        packed_skinned *slots = purr_alloc_zeroed(places, sizeof *slots);
        for (uint32_t i = 0; i < pack.skinned_places; i++) {
            const packed_skinned had = pack.skinned[i];
            if (had.at) slots[skinned_place(slots, places, had.at)] = had;
        }
        free(pack.skinned);
        pack.skinned = slots;
        pack.skinned_places = places;
    }
    // Keep a candidate, not a proof yet: a later malformed record may alias
    // this byte block when sanitizing writes clear that record.
    pack.skinned[skinned_place(pack.skinned, pack.skinned_places, data.at)] = (packed_skinned){.at = data.at};
    pack.skinned_count++;
}

static int compare_skinned_spans(const void *a, const void *b)
{
    const skinned_span *left = a, *right = b;
    return left->begin < right->begin ? -1 : left->begin > right->begin ? 1 : 0;
}

// Full validation permits first times in (-1, 0); sampling requires >=0.
// Cache this stronger fact once for an immutable blob, including channels
// outside any clip. A false result leaves the ordinary proof usable.
static bool nonnegative_first_times(const void *data, const uint32_t bytes)
{
    purr_skinned_data_view view;
    if (!purr_skinned_data_open(data, bytes, &view)) return false;
    for (uint32_t i = 0; i < view.channels; i++) {
        purr_skinned_channel_data channel;
        float time, value[4], in[4], out[4];
        if (!purr_skinned_data_channel(&view, i, &channel)
            || !purr_skinned_data_key(&view, &channel, 0u, &time, value, in, out) || !(time >= 0.0f)) return false;
    }
    return true;
}

static void index_skinned_spans(void)
{
    if (!pack.skinned_count) return;
    pack.skinned_spans = purr_alloc((size_t)pack.skinned_count * sizeof *pack.skinned_spans);
    uint32_t count = 0;
    for (uint32_t i = 0; i < pack.skinned_places; i++) {
        packed_skinned *model = &pack.skinned[i];
        if (!model->at) continue;
        const uint64_t offset = OFFSET(model->at) - PURR_PACK_BASE;
        uint32_t bytes;
        if (!flat_in(pack.region, pack.size, offset, 1u, &bytes)
            || !purr_skinned_data_validate(pack.region + offset + sizeof(purr_block), bytes)) continue;
        // Exhausting identities disables this optimization rather than reusing
        // a proof that something could still name.
        if (skinned_proof_identity == UINT64_MAX) continue;
        // Establish the proof only after every load-time sanitizing write.
        model->end = offset + sizeof(purr_block) + bytes;
        model->version = purr_hash(pack.region + offset + sizeof(purr_block), bytes);
        model->identity = ++skinned_proof_identity;
        model->nonnegative_first_times = nonnegative_first_times(pack.region + offset + sizeof(purr_block), bytes);
        pack.skinned_spans[count++] = (skinned_span){offset, model->end, i, 0u};
    }
    pack.skinned_span_count = count;
    qsort(pack.skinned_spans, count, sizeof *pack.skinned_spans, compare_skinned_spans);
    uint64_t end = 0;
    for (uint32_t i = 0; i < count; i++) {
        skinned_span *span = &pack.skinned_spans[i];
        if (span->end > end) end = span->end;
        span->prefix_end = end;
    }
}

// Generated defaults normally write disjoint geometry blocks. A forged raw
// pack can alias one with a canonical byte block, so invalidate only those
// proofs whose physical storage may have changed. Sorted spans keep ordinary
// default fills logarithmic even when thousands of models are imported.
static void changed_skinned_span(const uint64_t begin, const uint64_t end)
{
    uint32_t low = 0u, high = pack.skinned_span_count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        if (pack.skinned_spans[middle].prefix_end <= begin) low = middle + 1u;
        else high = middle;
    }
    for (uint32_t i = low; i < pack.skinned_span_count && pack.skinned_spans[i].begin < end; i++) {
        const skinned_span span = pack.skinned_spans[i];
        if (span.end > begin) pack.skinned[span.slot].end = 0u;
    }
}

static bool skinned_at(const purr_skinned_lists *model, const bool full, uint32_t *vertex, uint32_t *count)
{
    const uint64_t data = place_of(model->data.at, pack.size), vertices = place_of(model->vertices.at, pack.size);
    const uint64_t indices = place_of(model->indices.at, pack.size);
    uint32_t bytes, index_count, index_size;
    uint64_t version;
    purr_skinned_data_view view;
    if (!flat_at(data, 1u, &bytes) || (vertices & 15u) || (indices & 15u)
        || !purr_skinned_data_open(pack.region + data + sizeof(purr_block), bytes, &view)
        || (full && !purr_skinned_data_validate(view.data, bytes))
        || !mesh_at(pack.region, pack.size, vertices, indices, vertex, count) || !*vertex
        || !versioned_at(pack.region, pack.size, indices, &index_count, &index_size, &version)
        || *count != view.vertices || index_count != view.indices) return false;
    if (full) {
        // Typed geometry and the influence table address the same vertices.
        // The separately packed indices must also match the canonical ones.
        for (uint32_t i = 0; i < index_count; i++) {
            uint32_t actual, expected;
            memcpy(&actual, pack.region + indices + sizeof(purr_block) + (size_t)i * sizeof actual, sizeof actual);
            if (!purr_skinned_data_index(&view, i, &expected) || actual != expected) return false;
        }
    }
    return true;
}

static bool skinned_map_index_in(const uint8_t *region, const uint64_t size, const purr_pack_entry *e, const uint32_t count)
{
    uint32_t slots, records;
    if (!flat_in(region, size, e->offset, sizeof(skinned_entry), &records) || records != count
        || !flat_in(region, size, e->size, sizeof(uint32_t), &slots) || slots < 8u || (slots & (slots - 1u))
        || (uint64_t)count * 2u > slots) return false;
    const uint8_t *index = region + e->size + sizeof(purr_block);
    uint32_t live = 0;
    for (uint32_t i = 0; i < slots; i++) {
        uint32_t at;
        memcpy(&at, index + (size_t)i * sizeof at, sizeof at);
        if (at > count) return false;
        if (at) live++;
    }
    if (live != count) return false;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *row = region + e->offset + sizeof(purr_block) + (size_t)i * sizeof(skinned_entry);
        int64_t order;
        purr_handle key;
        uint32_t length;
        memcpy(&order, row, sizeof order);
        memcpy(&key, row + offsetof(skinned_entry, key), sizeof key);
        const uint64_t at = place_of(key, size);
        const uint8_t *text = (at & 15u) ? NULL : text_at(region, size, at, &length);
        if (order != (int64_t)i + 1 || !text) return false;
        // Every key must reach its own row before an empty slot. Together
        // with the live-slot count this also refuses duplicates and omissions.
        uint32_t slot = purr_map_hash_bytes(text, length) & (slots - 1u);
        for (;;) {
            uint32_t number;
            memcpy(&number, index + (size_t)slot * sizeof number, sizeof number);
            if (!number) return false;
            if (number == i + 1u) break;
            slot = (slot + 1u) & (slots - 1u);
        }
    }
    return true;
}

static bool skinned_map_index(const purr_pack_entry *e, const uint32_t count)
{
    return skinned_map_index_in(pack.region, pack.size, e, count);
}

static void check_skinned(void)
{
    for (uint32_t i = 0; i < pack.entry_count; i++) {
        purr_pack_entry *e = &pack.entries[i];
        const bool map = e->kind == PURR_PACK_SKINNED_MAP;
        if (!map && e->kind != PURR_PACK_SKINNED && e->kind != PURR_PACK_SKINNEDS) continue;
        const uint32_t each = map ? (uint32_t)sizeof(skinned_entry) : (uint32_t)sizeof(purr_skinned_lists);
        uint32_t count;
        if (!flat_at(e->offset, each, &count) || (e->kind == PURR_PACK_SKINNED && count != 1u)
            || (map && !skinned_map_index(e, count))) {
            e->offset = NOWHERE;
            if (!map) e->size = 0;
            continue;
        }
        for (uint32_t k = 0; k < count; k++) {
            uint8_t *row = pack.region + e->offset + sizeof(purr_block) + (size_t)k * each;
            purr_skinned_lists model;
            const uint32_t value_at = map ? (uint32_t)offsetof(skinned_entry, value) : 0u;
            memcpy(&model, row + value_at, sizeof model);
            uint32_t vertex, vertices;
            if (!skinned_at(&model, true, &vertex, &vertices)) {
                model = (purr_skinned_lists){0};
                memcpy(row + value_at, &model, sizeof model);
            } else note_skinned(model.data);
        }
        if (!map) e->size = count;
    }
}

// Whether a pack file of `size` bytes can have the header `h`, and the entries after it places in its region.
static bool file_is_whole(const purr_pack_header *h, const purr_pack_entry *entries, const uint64_t size)
{
    if (memcmp(h->magic, PURR_PACK_MAGIC, 8) != 0 || h->version != PURR_PACK_VERSION) return false;
    const uint64_t table_end = (uint64_t)sizeof *h + (uint64_t)h->entries * sizeof(purr_pack_entry);
    if (table_end > h->region_at || h->region_size > size || h->region_at != size - h->region_size) return false;
    for (uint32_t i = 0; entries && i < h->entries; i++) {
        if (entries[i].offset >= h->region_size && h->region_size) return false;
    }
    return true;
}

// The region in memory of its own is a whole number of slots of the scratch
// area's, as a piece of it is, so that reading a block's last bytes and
// the one after them stays in the region's memory
static uint64_t slots_for(const uint64_t bytes)
{
    return (bytes + PURR_SCRATCH_BYTES - 1u) & ~(uint64_t)(PURR_SCRATCH_BYTES - 1u);
}

// The loaded pack is the file with the header `h` and these entries, whose region's bytes are in `region`: memory
// this takes. Nothing is loaded as this is called.
static void take_region(const purr_pack_header *h, const purr_pack_entry *entries, uint8_t *region)
{
    memcpy(pack.digest, h->digest, sizeof pack.digest); // The build hashed it (purr_pack_end)
    pack.region = region;
    pack.size = h->region_size;
    pack.entries = purr_alloc(h->entries ? h->entries * sizeof(purr_pack_entry) : 16u);
    memcpy(pack.entries, entries, (size_t)h->entries * sizeof(purr_pack_entry));
    pack.entry_count = h->entries;
    check_meshes();
    check_skinned();
    index_skinned_spans();
    pack.epoch++;
    __atomic_add_fetch(&generation, 1u, __ATOMIC_RELEASE);
    purr_pack_region_size = pack.size;
    purr_pack_use();
}

// ---------------------------------------------------------------------------
// A pack compressed (purr/pack.h). The builder's half is pack.c.

// An LZ4 block of `size` bytes into exactly `want` bytes at `out`: false for one that isn't that, with nothing
// read or written outside either. A match reaches back no further than the block's own first byte.
static bool lz_read(const uint8_t *in, const size_t size, uint8_t *out, const size_t want)
{
    size_t i = 0, o = 0;
    while (i < size) {
        const uint8_t token = in[i++];
        size_t literals = token >> 4;
        if (literals == 15u) {
            uint8_t more;
            do {
                if (i >= size) return false;
                more = in[i++];
                literals += more;
            } while (more == 255u);
        }
        if (literals > size - i || literals > want - o) return false;
        // Short runs are most of them: 16 bytes at once where both sides have them
        if (literals <= 16u && size - i >= 16u && want - o >= 16u) memcpy(out + o, in + i, 16u);
        else memcpy(out + o, in + i, literals);
        i += literals;
        o += literals;
        if (i == size) break; // The last sequence is literals alone
        if (size - i < 2u) return false;
        const size_t back = (size_t)in[i] | (size_t)in[i + 1u] << 8;
        i += 2u;
        if (!back || back > o) return false;
        size_t length = (token & 15u) + 4u;
        if ((token & 15u) == 15u) {
            uint8_t more;
            do {
                if (i >= size) return false;
                more = in[i++];
                length += more;
            } while (more == 255u);
        }
        if (length > want - o) return false;
        const uint8_t *from = out + o - back;
        uint8_t *to = out + o;
        o += length;
        if (back >= 8u && want - o >= 8u) {
            // Eight bytes a step, which may write up to 7 past the match: into bytes the block has yet to fill
            for (size_t n = 0; n < length; n += 8u) memcpy(to + n, from + n, 8u);
        } else {
            for (size_t n = 0; n < length; n++) to[n] = from[n]; // Bytes it has just written are read again
        }
    }
    return o == want;
}

// How many bytes of a pack file of `size` its piece `i` is.
static uint32_t piece_bytes(const uint64_t size, const uint32_t i)
{
    const uint64_t at = (uint64_t)i * PURR_PACK_PIECE;
    return (uint32_t)(size - at < PURR_PACK_PIECE ? size - at : PURR_PACK_PIECE);
}

// Whether `size` bytes are a whole compressed pack: its header, a size for each piece, and as many bytes as those
// say, none of them more than its piece or fewer than LZ4 can make of one (so the file's own size bounds the
// memory it asks for).
static bool compressed_is_whole(const uint8_t *bytes, const size_t size, purr_pack_compressed_header *h)
{
    if (size < sizeof *h) return false;
    memcpy(h, bytes, sizeof *h);
    if (memcmp(h->magic, PURR_PACK_COMPRESSED_MAGIC, 8) != 0 || h->version != PURR_PACK_COMPRESSED_VERSION) return false;
    if (h->size < sizeof(purr_pack_header) || h->size > PURR_PACK_BASE) return false;
    if ((h->size + PURR_PACK_PIECE - 1u) / PURR_PACK_PIECE != h->pieces) return false;
    uint64_t at = sizeof *h + (uint64_t)h->pieces * sizeof(uint32_t);
    if (at > size) return false;
    for (uint32_t i = 0; i < h->pieces; i++) {
        uint32_t stored;
        memcpy(&stored, bytes + sizeof *h + (size_t)i * sizeof stored, sizeof stored);
        const uint32_t whole = piece_bytes(h->size, i);
        if (!stored || stored > whole || whole / 255u > stored || stored > size - at) return false;
        at += stored;
    }
    return at == size;
}

// Pieces `first` to `last` (not included) of the compressed pack `bytes`, which is whole, one after another at
// `out`. *at is where piece `first` is in the file, and where piece `last` is after.
static bool read_pieces(const uint8_t *bytes, const purr_pack_compressed_header *h, const uint32_t first, const uint32_t last,
                        uint64_t *at, uint8_t *out)
{
    for (uint32_t i = first; i < last; i++) {
        uint32_t stored;
        memcpy(&stored, bytes + sizeof *h + (size_t)i * sizeof stored, sizeof stored);
        const uint32_t whole = piece_bytes(h->size, i);
        if (stored == whole) memcpy(out, bytes + *at, whole); // Kept as it is
        else if (!lz_read(bytes + *at, stored, out, whole)) return false;
        *at += stored;
        out += whole;
    }
    return true;
}

uint8_t *purr_pack_expand(const uint8_t *bytes, const size_t size, size_t *pack_size)
{
    purr_pack_compressed_header c;
    if (!compressed_is_whole(bytes, size, &c) || c.size > SIZE_MAX) return NULL;
    uint8_t *out = purr_alloc((size_t)c.size);
    uint64_t at = sizeof c + (uint64_t)c.pieces * sizeof(uint32_t);
    if (!read_pieces(bytes, &c, 0, c.pieces, &at, out)) {
        free(out);
        return NULL;
    }
    *pack_size = (size_t)c.size;
    return out;
}

// Loads a compressed pack. The pieces before its region (its header and entries: one piece, but for a pack with
// tens of thousands of entries) are read into memory let go of after; every other piece is read where the region
// has it, so the pack is never in memory twice. The pack loaded before stays until all of this one has been read.
static bool load_compressed(const uint8_t *bytes, const size_t size)
{
    purr_pack_compressed_header c;
    if (!compressed_is_whole(bytes, size, &c)) return false;
    uint64_t at = sizeof c + (uint64_t)c.pieces * sizeof(uint32_t);
    uint64_t front_bytes = piece_bytes(c.size, 0);
    uint8_t *front = purr_alloc((size_t)front_bytes);
    uint8_t *region = NULL;
    purr_pack_header h = {0};
    bool ok = read_pieces(bytes, &c, 0, 1, &at, front);
    if (ok) {
        memcpy(&h, front, sizeof h);
        ok = file_is_whole(&h, NULL, c.size);
    }
    // The pieces that start before the region: the last of them has its first bytes too
    uint32_t before = 1;
    if (ok && h.region_at > front_bytes) {
        before = (uint32_t)((h.region_at + PURR_PACK_PIECE - 1u) / PURR_PACK_PIECE);
        const uint64_t all = before == c.pieces ? c.size : (uint64_t)before * PURR_PACK_PIECE;
        ok = all <= SIZE_MAX;
        if (ok) {
            front = purr_realloc(front, (size_t)front_bytes, (size_t)all);
            ok = read_pieces(bytes, &c, 1, before, &at, front + front_bytes);
            front_bytes = all;
        }
    }
    const uint64_t room = ok ? slots_for(h.region_size) : 0u;
    ok = ok && h.region_size <= PURR_PACK_BASE && room <= SIZE_MAX; // More than memory holds
    if (ok) {
        region = purr_alloc(room ? (size_t)room : 16u);
        if (front_bytes > h.region_at) memcpy(region, front + h.region_at, (size_t)(front_bytes - h.region_at));
        ok = read_pieces(bytes, &c, before, c.pieces, &at, region + (front_bytes - h.region_at));
    }
    const purr_pack_entry *entries = (const purr_pack_entry *)(const void *)(front + sizeof h);
    ok = ok && file_is_whole(&h, entries, c.size);
    if (ok) {
        purr_pack_unload();
        take_region(&h, entries, region);
    } else free(region);
    free(front);
    return ok;
}

// What a reader offered (purr_pack_give), until the next load
static struct {
    uint8_t *bytes;
    size_t size, room;
} offered;

void purr_pack_give(uint8_t *bytes, const size_t size, const size_t room)
{
    offered.bytes = bytes;
    offered.size = size;
    offered.room = room;
}

bool purr_pack_given(const uint8_t *bytes)
{
    return bytes && pack.given == bytes;
}

bool purr_pack_load(const uint8_t *bytes, const size_t size)
{
    uint8_t *given = offered.bytes == bytes && offered.size == size ? offered.bytes : NULL;
    const size_t given_room = offered.room;
    offered.bytes = NULL; // This load's, or nobody's
    if (size >= 8u && memcmp(bytes, PURR_PACK_COMPRESSED_MAGIC, 8) == 0) return load_compressed(bytes, size);
    purr_pack_header h;
    if (size < sizeof h) return false;
    memcpy(&h, bytes, sizeof h);
    const purr_pack_entry *entries = (const purr_pack_entry *)(const void *)(bytes + sizeof h);
    if (!file_is_whole(&h, entries, size)) return false;
    const uint64_t room = slots_for(h.region_size);
    if (h.region_size > PURR_PACK_BASE || room > SIZE_MAX) return false; // More than memory holds
    purr_pack_unload();
    // Where the file was read: its region is the loaded pack's, with no copy, as long as the slots it's a whole
    // number of have their room there too
    if (given && h.region_at <= given_room && room <= given_room - h.region_at) {
        memset(given + size, 0, (size_t)(h.region_at + room - size)); // As purr_alloc's memory: zero past the file
        take_region(&h, entries, given + h.region_at);
        pack.given = given;
        return true;
    }
    uint8_t *region = purr_alloc(room ? (size_t)room : 16u);
    memcpy(region, bytes + h.region_at, (size_t)h.region_size);
    take_region(&h, entries, region);
    return true;
}

void purr_pack_unload(void)
{
    purr_asset_pack_clear();
    memset(pack.digest, 0, sizeof pack.digest);
    free(pack.given ? pack.given : pack.region);
    pack.given = NULL;
    free(pack.entries);
    free(pack.skinned);
    free(pack.skinned_spans);
    pack.skinned = NULL;
    pack.skinned_spans = NULL;
    pack.skinned_count = pack.skinned_places = 0;
    pack.skinned_span_count = 0;
    pack.region = NULL;
    pack.entries = NULL;
    pack.size = 0;
    pack.entry_count = 0;
    pack.epoch++;
    __atomic_add_fetch(&generation, 1u, __ATOMIC_RELEASE);
    purr_pack_region_size = 0;
    purr_pack_use();
}

void purr_pack_digest(uint8_t digest[32])
{
    memcpy(digest, pack.digest, 32);
}

void purr_pack_use(void)
{
    if (mapped_epoch == pack.epoch) return;
    mapped_epoch = pack.epoch;
    purr_pack_memory = (char *)pack.region;
}

const purr_pack_entry *purr_pack_find(const char *qualified, const uint32_t kind)
{
    uint8_t name[32];
    purr_sha256_of(qualified, strlen(qualified), name);
    return purr_pack_find_id(name, kind);
}

const purr_pack_entry *purr_pack_entry_at(const uint32_t i)
{
    return i < pack.entry_count ? &pack.entries[i] : NULL;
}

const purr_pack_entry *purr_pack_find_id(const uint8_t name[32], const uint32_t kind)
{
    if (!name) return NULL;
    for (uint32_t i = 0; i < pack.entry_count; i++) {
        const purr_pack_entry *e = &pack.entries[i];
        if (e->kind == kind && memcmp(e->name, name, 32) == 0) return e;
    }
    return NULL;
}

purr_handle purr_pack_handle(const purr_pack_entry *e)
{
    return e && e->offset != NOWHERE ? tagged(e->offset) : 0u;
}

const purr_pack_entry *purr_pack_find_mesh(const char *qualified, const uint32_t kind, const uint32_t layout)
{
    const purr_pack_entry *e = purr_pack_find(qualified, kind);
    return e && e->extra == layout ? e : NULL;
}

const purr_pack_entry *purr_pack_find_mesh_id(const uint8_t name[32], const uint32_t kind, const uint32_t layout)
{
    const purr_pack_entry *e = purr_pack_find_id(name, kind);
    return e && e->extra == layout ? e : NULL;
}

purr_map purr_pack_mesh_map_of(const purr_pack_entry *e)
{
    if (!e || e->kind != PURR_PACK_MESHES || e->offset == NOWHERE) return (purr_map){0};
    const uint32_t count = count_at(pack.region, pack.size, e->offset, sizeof(mesh_entry));
    return (purr_map){.entries = {tagged(e->offset)}, .index = {tagged(e->size)}, .live = count, .last_order = count};
}

purr_mesh_lists purr_pack_mesh_of(const purr_pack_entry *e, const uint32_t vertex)
{
    uint32_t said, count;
    if (!e || e->kind != PURR_PACK_MESH || !mesh_at(pack.region, pack.size, e->offset, e->size, &said, &count) || said != vertex) {
        return (purr_mesh_lists){{0}, {0}};
    }
    return (purr_mesh_lists){{tagged(e->offset)}, {tagged(e->size)}};
}

void *purr_pack_mesh_open(const purr_pack_entry *e, const uint32_t k, const uint32_t vertex, uint32_t *count)
{
    static uint8_t none;
    *count = 0;
    if (!e || e < pack.entries || e >= pack.entries + pack.entry_count) return NULL;
    uint64_t vertices = NOWHERE, indices = NOWHERE;
    if (e->kind == PURR_PACK_MESH) {
        if (k > 0) return NULL;
        vertices = e->offset, indices = e->size;
    } else if (e->kind == PURR_PACK_MESH_LIST || e->kind == PURR_PACK_MESHES) {
        const bool list = e->kind == PURR_PACK_MESH_LIST;
        const uint32_t each = list ? (uint32_t)sizeof(purr_mesh_lists) : (uint32_t)sizeof(mesh_entry);
        if (e->offset == NOWHERE || k >= count_at(pack.region, pack.size, e->offset, each)) return NULL;
        const uint8_t *elements = pack.region + e->offset + sizeof(purr_block);
        const purr_mesh_lists *m = list ? &((const purr_mesh_lists *)(const void *)elements)[k]
                                        : &((const mesh_entry *)(const void *)elements)[k].value;
        vertices = place_of(m->vertices.at, pack.size), indices = place_of(m->indices.at, pack.size);
    } else {
        return NULL;
    }
    uint32_t said, there;
    if (!mesh_at(pack.region, pack.size, vertices, indices, &said, &there) || said != vertex) return &none;
    *count = there;
    return pack.region + vertices + sizeof(purr_block);
}

void purr_pack_mesh_updated(void *vertices, const uint32_t vertex)
{
    purr_asset_pack_clear();
    // The caller has written the vertices, wherever they are.
    __atomic_add_fetch(&generation, 1u, __ATOMIC_RELEASE);
    if (!pack.region || !vertices) return;
    const uintptr_t begin = (uintptr_t)pack.region, at = (uintptr_t)vertices;
    if (at < begin || at - begin < sizeof(purr_block) || at - begin > pack.size) return;
    const uint64_t offset = at - begin - sizeof(purr_block);
    uint32_t count, said;
    uint64_t version;
    if (!versioned_at(pack.region, pack.size, offset, &count, &said, &version) || said != vertex) return;
    // Defaults can read other assets: their resulting bytes, rather than the
    // unchanged model's file hash, tell whoever keeps a copy whether it's current.
    // Hash once after filling, never as it's read; shared blocks and repeated
    // loads of the same values keep the same version.
    version = purr_hash(vertices, (size_t)count * vertex);
    if (!version) version = 1;
    const purr_block *b = (const purr_block *)(const void *)(pack.region + offset);
    changed_skinned_span(offset, offset + purr_block_next(b) + sizeof version);
    memcpy(pack.region + offset + purr_block_next(b), &version, sizeof version);
}

uint64_t purr_pack_generation(void)
{
    return __atomic_load_n(&generation, __ATOMIC_ACQUIRE);
}

// Locate a record only through an entry of the current pack. Comparisons use
// integer addresses, so a stale or separately copied entry is safe to reject.
static bool skinned_record(const purr_pack_entry *e, const uint32_t k, purr_skinned_lists *model)
{
    const uintptr_t at = (uintptr_t)e, first = (uintptr_t)pack.entries;
    if (!e || !pack.entries || at < first || at - first >= (size_t)pack.entry_count * sizeof *e
        || (at - first) % sizeof *e) return false;
    const bool map = e->kind == PURR_PACK_SKINNED_MAP;
    if (!map && e->kind != PURR_PACK_SKINNED && e->kind != PURR_PACK_SKINNEDS) return false;
    const uint32_t each = map ? (uint32_t)sizeof(skinned_entry) : (uint32_t)sizeof(purr_skinned_lists);
    uint32_t count;
    if (!flat_at(e->offset, each, &count) || k >= count) return false;
    const uint8_t *row = pack.region + e->offset + sizeof(purr_block) + (size_t)k * each;
    memcpy(model, row + (map ? offsetof(skinned_entry, value) : 0u), sizeof *model);
    return true;
}

purr_skinned_lists purr_pack_skinned_of(const purr_pack_entry *e, const uint32_t vertex)
{
    purr_skinned_lists model;
    uint32_t said, count;
    if (!skinned_record(e, 0u, &model) || e->kind != PURR_PACK_SKINNED || !skinned_at(&model, false, &said, &count)
        || said != vertex) return (purr_skinned_lists){0};
    return model;
}

purr_map purr_pack_skinned_map_of(const purr_pack_entry *e)
{
    purr_skinned_lists unused;
    uint32_t count;
    if (!e || e->kind != PURR_PACK_SKINNED_MAP || !flat_at(e->offset, sizeof(skinned_entry), &count)
        || (count && !skinned_record(e, 0u, &unused)) || !skinned_map_index(e, count)) return (purr_map){0};
    return (purr_map){.entries = {tagged(e->offset)}, .index = {tagged(e->size)}, .live = count, .last_order = count};
}

void *purr_pack_skinned_open(const purr_pack_entry *e, const uint32_t k, const uint32_t vertex, uint32_t *count)
{
    static uint8_t none;
    *count = 0;
    purr_skinned_lists model;
    if (!skinned_record(e, k, &model)) return NULL;
    uint32_t said, there;
    if (!skinned_at(&model, false, &said, &there) || said != vertex) return &none;
    *count = there;
    return pack.region + place_of(model.vertices.at, pack.size) + sizeof(purr_block);
}

bool purr_pack_skinned_content(const uint8_t *bytes, const size_t size, const char *qualified, const uint32_t kind,
                               const uint32_t layout, const uint8_t *hashes, const uint32_t count)
{
    if (!bytes || !qualified || (!hashes && count) || size < sizeof(purr_pack_header)
        || (kind != PURR_PACK_SKINNED && kind != PURR_PACK_SKINNEDS && kind != PURR_PACK_SKINNED_MAP)
        || (kind == PURR_PACK_SKINNED && count != 1u)) return false;
    purr_pack_header header;
    memcpy(&header, bytes, sizeof header);
    const uint64_t table_end = (uint64_t)sizeof header + (uint64_t)header.entries * sizeof(purr_pack_entry);
    if (memcmp(header.magic, PURR_PACK_MAGIC, sizeof header.magic) || header.version != PURR_PACK_VERSION
        || table_end > header.region_at || (header.region_at & 15u) || header.region_size > size
        || header.region_at != size - header.region_size) return false;
    uint8_t named[32];
    purr_sha256_of(qualified, strlen(qualified), named);
    purr_pack_entry found = {0};
    bool had = false;
    for (uint32_t i = 0; i < header.entries; i++) {
        purr_pack_entry e;
        memcpy(&e, bytes + sizeof header + (size_t)i * sizeof e, sizeof e);
        if (memcmp(e.name, named, sizeof named)) continue;
        if (had || e.kind != kind || e.extra != layout) return false;
        found = e;
        had = true;
    }
    if (!had) return false;
    const uint8_t *region = bytes + header.region_at;
    const bool map = kind == PURR_PACK_SKINNED_MAP;
    const uint32_t each = map ? (uint32_t)sizeof(skinned_entry) : (uint32_t)sizeof(purr_skinned_lists);
    uint32_t records;
    if (!flat_in(region, header.region_size, found.offset, each, &records) || records != count
        || (!map && found.size != count)) return false;
    if (map && !skinned_map_index_in(region, header.region_size, &found, count)) return false;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *row = region + found.offset + sizeof(purr_block) + (size_t)i * each;
        purr_sha256 content;
        purr_sha256_init(&content);
        if (map) {
            purr_handle key;
            uint32_t length;
            memcpy(&key, row + offsetof(skinned_entry, key), sizeof key);
            const uint64_t at = place_of(key, header.region_size);
            const uint8_t *text = (at & 15u) ? NULL : text_at(region, header.region_size, at, &length);
            if (!text) return false;
            purr_sha256_add(&content, text, length);
        }
        purr_skinned_lists model;
        memcpy(&model, row + (map ? offsetof(skinned_entry, value) : 0u), sizeof model);
        const uint64_t at = place_of(model.data.at, header.region_size);
        uint32_t length;
        purr_skinned_data_view view;
        if (!flat_in(region, header.region_size, at, 1u, &length)
            || !purr_skinned_data_open(region + at + sizeof(purr_block), length, &view)) return false;
        uint8_t actual[32];
        purr_sha256_add(&content, view.data, length);
        purr_sha256_end(&content, actual);
        if (memcmp(actual, hashes + (size_t)i * sizeof actual, sizeof actual)) return false;
    }
    return true;
}

bool purr_pack_list_version(const purr_list list, const uint32_t element, uint64_t *version)
{
    if (!pack.region || !purr_pack_holds(list.at)) return false;
    uint32_t count, said;
    return versioned_at(pack.region, pack.size, purr_handle_offset(list.at) - PURR_PACK_BASE, &count, &said, version) && said == element;
}

// The bytes before a levels block's indices (the builder's levels_block).
enum { LEVELS_HEAD = 28 * 4 };

bool purr_pack_list_levels(const purr_list indices, purr_mesh_levels *levels)
{
    if (!pack.region || !purr_pack_holds(indices.at)) return false;
    const uint64_t offset = purr_handle_offset(indices.at) - PURR_PACK_BASE;
    uint32_t count, said;
    uint64_t version;
    if (!versioned_at(pack.region, pack.size, offset, &count, &said, &version) || said != sizeof(uint32_t)) return false;
    // Where they are is the word after the element's bytes, which versioned_at found whole
    purr_block b;
    memcpy(&b, pack.region + offset, sizeof b);
    uint64_t at;
    memcpy(&at, pack.region + offset + purr_block_next(&b) + 2u * sizeof version, sizeof at);
    // 1 + where they are: 0 is a mesh with none
    if (at == 0 || (--at & 3u) || at > pack.size || sizeof b + LEVELS_HEAD > pack.size - at) return false;
    uint32_t words[LEVELS_HEAD / 4];
    memcpy(words, pack.region + at + sizeof b, sizeof words);
    purr_mesh_levels found = {.count = words[4], .index_count = words[5]};
    if (found.count == 0 || found.count > PURR_MESH_LEVELS
        || (uint64_t)at + sizeof b + LEVELS_HEAD + (uint64_t)found.index_count * sizeof(uint32_t) > pack.size) {
        return false;
    }
    memcpy(found.center, &words[0], sizeof found.center);
    memcpy(&found.radius, &words[3], sizeof found.radius);
    memcpy(&found.multiplier, &words[27], sizeof found.multiplier);
    if (!(found.multiplier >= 0.0f) || found.multiplier > FLT_MAX) return false;
    if (found.multiplier == 0.0f) found.multiplier = 1.0f;
    float before = 0.0f;
    for (uint32_t i = 0; i < found.count; i++) {
        memcpy(&found.error[i], &words[6u + i * 3u], sizeof(float));
        found.first[i] = words[7u + i * 3u];
        found.indices[i] = words[8u + i * 3u];
        // A level is whole triangles within the indices, off by a number no less than the level before's
        if (found.indices[i] % 3u || found.first[i] > found.index_count || found.indices[i] > found.index_count - found.first[i]
            || !(found.error[i] >= before) || found.error[i] > 3.0e38f) {
            return false;
        }
        before = found.error[i];
    }
    if (!(found.radius >= 0.0f) || found.radius > 3.0e38f) return false;
    for (uint32_t i = 0; i < 3u; i++) {
        if (!(found.center[i] >= -3.0e38f && found.center[i] <= 3.0e38f)) return false;
    }
    found.index = (const uint32_t *)(const void *)(pack.region + at + sizeof b + LEVELS_HEAD);
    *levels = found;
    return true;
}

bool purr_pack_skinned_proof(const purr_list data, uint64_t *identity, uint64_t *version)
{
    if (!pack.region || !pack.skinned_places) return false;
    const packed_skinned *found = &pack.skinned[skinned_place(pack.skinned, pack.skinned_places, data.at)];
    if (!found->at || !found->end) return false;
    if (identity) *identity = found->identity;
    if (version) *version = found->version;
    return true;
}

bool purr_pack_skinned_version(const purr_list data, uint64_t *version)
{
    const purr_asset_data *asset = purr_asset_list(data);
    if (asset && asset->skinned && version) { *version = asset->version; return true; }
    return version && purr_pack_skinned_proof(data, NULL, version);
}

bool purr_pack_skinned_sample_proof(const purr_list data, bool *nonnegative)
{
    const purr_asset_data *asset = purr_asset_list(data);
    if (asset && asset->skinned) { if (nonnegative) *nonnegative = asset->nonnegative; return true; }
    if (!pack.region || !pack.skinned_places) return false;
    const packed_skinned *found = &pack.skinned[skinned_place(pack.skinned, pack.skinned_places, data.at)];
    if (!found->at || !found->end) return false;
    if (nonnegative) *nonnegative = found->nonnegative_first_times;
    return true;
}

purr_str purr_pack_text(const purr_pack_entry *e)
{
    if (!e) return PURR_STR_EMPTY;
    const purr_block *b = (const purr_block *)(const void *)(pack.region + e->offset);
    return (purr_str){(const char *)(b + 1), (int32_t)b->a, (int32_t)e->extra};
}

purr_map purr_pack_map_of(const purr_pack_entry *e)
{
    if (!e) return (purr_map){0};
    return (purr_map){.entries = {tagged(e->offset)}, .index = {tagged(e->size)}, .live = e->extra, .last_order = e->extra};
}

uint64_t purr_pack_grid_version(const purr_grid g)
{
    const purr_block *b = (const purr_block *)(const void *)purr_pack_span(purr_handle_offset(g.at), sizeof(purr_block));
    return b ? (uint64_t)b->a | (uint64_t)b->b << 32 : 0u;
}

const uint8_t *purr_pack_span(const uint64_t offset, const uint64_t bytes)
{
    if (!pack.region || offset < PURR_PACK_BASE) return NULL;
    const uint64_t at = offset - PURR_PACK_BASE;
    return at <= pack.size && bytes <= pack.size - at ? pack.region + at : NULL;
}
