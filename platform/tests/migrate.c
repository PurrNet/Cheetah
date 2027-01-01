// Carrying a world over to a build whose data layout changed (purr/migrate.h):
// the rules, on an old and a new layout written by hand, then the layout purrc
// describes for platform/tests/migrate.purr.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/checkpoint.h"
#include "purr/intake.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

#define FIELD(T, f, type, kind, dim, decl) {#f, type, kind, dim, decl, offsetof(T, f), sizeof(((T *)0)->f), 0, false}

PURR_TEST(migrate_preserves_logical_entity_clock_at_a_changed_header_offset)
{
    typedef struct before_header { uint64_t padding, clock, occurrences[2], main_occurrence; } before_header;
    typedef struct after_header { uint64_t padding[3], clock, occurrences[3], main_occurrence; } after_header;
    purr_layout before = {.match = {.size = sizeof(before_header), .input = -1,
        .identity_clock = offsetof(before_header, clock),
        .lifecycle_occurrences = offsetof(before_header, occurrences), .lifecycle_count = 2,
        .main_occurrence = offsetof(before_header, main_occurrence)}};
    purr_layout after = {.match = {.size = sizeof(after_header), .input = -1,
        .identity_clock = offsetof(after_header, clock),
        .lifecycle_occurrences = offsetof(after_header, occurrences), .lifecycle_count = 3,
        .main_occurrence = offsetof(after_header, main_occurrence)}};
    uint8_t bytes[128] = {0};
    const uint64_t clock = (UINT64_C(1) << 40) + 73;
    memcpy(bytes + before.match.identity_clock, &clock, sizeof clock);
    const uint64_t occurrences[2] = {7, (UINT64_C(1) << 38) + 11};
    memcpy(bytes + before.match.lifecycle_occurrences, occurrences, sizeof occurrences);
    const uint64_t main_occurrence = (UINT64_C(1) << 34) + 9;
    memcpy(bytes + before.match.main_occurrence, &main_occurrence, sizeof main_occurrence);
    purr_writer writer = {bytes, sizeof bytes, before.match.size, false, false};
    purr_entities empty = {0};
    purr_entities_pack(&empty, &writer);
    purr_write_u32(&writer, 0);
    PURR_REQUIRE(!writer.overflow);
    void *migrated = NULL;
    uint32_t size = 0;
    purr_migration result;
    PURR_REQUIRE(purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
    uint64_t actual = 0;
    memcpy(&actual, (const uint8_t *)migrated + after.match.identity_clock, sizeof actual);
    PURR_CHECK(actual == clock);
    uint64_t carried[3];
    memcpy(carried, (const uint8_t *)migrated + after.match.lifecycle_occurrences, sizeof carried);
    PURR_CHECK(carried[0] == occurrences[0] && carried[1] == occurrences[1] && carried[2] == 0);
    memcpy(&actual, (const uint8_t *)migrated + after.match.main_occurrence, sizeof actual);
    PURR_CHECK(actual == main_occurrence);
    free(migrated);

    after.match.main_occurrence = after.match.size - 1;
    uint32_t layout_size = 0;
    void *layout_bytes = purr_layout_pack(&after, &layout_size);
    PURR_REQUIRE(layout_bytes != NULL);
    PURR_CHECK(purr_layout_unpack(layout_bytes, layout_size) == NULL);
    free(layout_bytes);
    PURR_CHECK(!purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
    after.match.main_occurrence = offsetof(after_header, main_occurrence);
    before.match.main_occurrence = 0;
    PURR_CHECK(!purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
    before.match.main_occurrence = offsetof(before_header, main_occurrence);

    // A missing, zero or out-of-bounds clock cannot silently restart IDs.
    memset(bytes + before.match.identity_clock, 0, sizeof clock);
    PURR_CHECK(!purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
    PURR_CHECK(migrated == NULL && size == 0 && strstr(result.failed, "entity numbering is invalid") != NULL);
    before.match.identity_clock = before.match.size - 1;
    PURR_CHECK(!purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
    before.match.identity_clock = 0;
    PURR_CHECK(!purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
    before.match.identity_clock = offsetof(before_header, clock);
    before.match.lifecycle_count = UINT32_MAX;
    PURR_CHECK(!purr_migrate_world(&before, &before.match, bytes, writer.size, &after, &after.match, &migrated, &size, &result));
}

typedef struct aligned_local {
    int64_t kept, added;
} aligned_local;

static void aligned_local_defaults(void *value)
{
    // Fail portably before a typed store: Windows ASan does not check alignment.
    PURR_REQUIRE((uintptr_t)value % _Alignof(aligned_local) == 0);
    *(aligned_local *)value = (aligned_local){.added = 99};
}

PURR_TEST(migrate_local_defaults_are_aligned_at_every_packed_offset)
{
    const purr_layout_field fields[] = {
        FIELD(aligned_local, kept, "long", PURR_LAYOUT_LONG, 1, -1),
        FIELD(aligned_local, added, "long", PURR_LAYOUT_LONG, 1, -1),
    };
    const purr_layout_type old_type = {"Unit local", sizeof(int64_t), false, 1, fields, NULL};
    const purr_layout_type new_type = {"Unit local", sizeof(aligned_local), false, 2, fields, aligned_local_defaults};
    const purr_layout_place attached = {0, 0, false};
    purr_layout before = {.type_count = 1, .types = &old_type,
        .local = {.input = -1, .attached_count = 1, .attached = &attached}};
    purr_layout after = {.type_count = 1, .types = &new_type, .local = before.local};
    const purr_entity entities[] = {{3, 1}, {7, 5}, {9, 3}};
    const int64_t values[] = {INT64_C(0x1122334455667788), -7, 42};
    for (uint32_t prefix = 1; prefix <= _Alignof(aligned_local); prefix++) {
        before.local.size = after.local.size = prefix;
        for (uint32_t count = 1; count <= 3; count++) {
            uint8_t packed[256] = {0};
            purr_writer writer = {packed, sizeof packed, prefix, false, false};
            purr_entities empty = {0};
            purr_entities_pack(&empty, &writer);
            purr_write_u32(&writer, 0); // No queued changes
            purr_write_u32(&writer, count);
            purr_write_bytes(&writer, entities, count * sizeof *entities);
            purr_write_bytes(&writer, values, count * sizeof *values);
            PURR_REQUIRE(!writer.overflow);
            void *bytes = NULL;
            uint32_t size = 0;
            purr_migration migration;
            PURR_REQUIRE(purr_migrate_world(&before, &before.local, packed, writer.size,
                &after, &after.local, &bytes, &size, &migration));
            purr_reader reader = {bytes, size, prefix, false};
            PURR_REQUIRE(purr_entities_unpack(&empty, &reader));
            PURR_CHECK(purr_read_u32(&reader) == 0);
            PURR_CHECK(purr_read_u32(&reader) == count);
            const void *ids = purr_read_bytes(&reader, count * sizeof *entities);
            PURR_REQUIRE(ids != NULL);
            PURR_CHECK(memcmp(ids, entities, count * sizeof *entities) == 0);
            for (uint32_t row = 0; row < count; row++) {
                aligned_local value;
                const void *at = purr_read_bytes(&reader, sizeof value);
                PURR_REQUIRE(at != NULL);
                memcpy(&value, at, sizeof value);
                PURR_CHECK(value.kept == values[row] && value.added == 99);
            }
            PURR_CHECK(!reader.failed && reader.at == size);
            purr_entities_free(&empty);
            free(bytes);
        }
    }
}

typedef struct byte_before {
    uint8_t a, b, c, keep;
    int32_t narrow;
} byte_before;

typedef struct byte_after {
    int32_t a;
    int64_t b;
    float c;
    uint8_t keep, narrow;
} byte_after;

static void byte_after_defaults(void *value)
{
    memset(value, 0, sizeof(byte_after));
    ((byte_after *)value)->narrow = 9;
}

typedef struct double_before {
    uint8_t small;
    int32_t count;
    int64_t large;
    float scalar;
    purr_float3 vector;
    double retained;
    double narrowed;
} double_before;

typedef struct double_after {
    double small, count, large, scalar;
    purr_double3 vector;
    double retained;
    float narrowed;
} double_after;

static void double_after_defaults(void *value)
{
    memset(value, 0, sizeof(double_after));
    ((double_after *)value)->narrowed = 7.0f;
}

PURR_TEST(migrate_double_fields_widen_and_narrowing_resets_to_defaults)
{
    const purr_layout_field before_fields[] = {
        FIELD(double_before, small, "byte", PURR_LAYOUT_BYTE, 1, -1),
        FIELD(double_before, count, "int", PURR_LAYOUT_INT, 1, -1),
        FIELD(double_before, large, "long", PURR_LAYOUT_LONG, 1, -1),
        FIELD(double_before, scalar, "float", PURR_LAYOUT_FLOAT, 1, -1),
        FIELD(double_before, vector, "float3", PURR_LAYOUT_FLOAT, 3, -1),
        FIELD(double_before, retained, "double", PURR_LAYOUT_DOUBLE, 1, -1),
        FIELD(double_before, narrowed, "double", PURR_LAYOUT_DOUBLE, 1, -1),
    };
    const purr_layout_field after_fields[] = {
        FIELD(double_after, small, "double", PURR_LAYOUT_DOUBLE, 1, -1),
        FIELD(double_after, count, "double", PURR_LAYOUT_DOUBLE, 1, -1),
        FIELD(double_after, large, "double", PURR_LAYOUT_DOUBLE, 1, -1),
        FIELD(double_after, scalar, "double", PURR_LAYOUT_DOUBLE, 1, -1),
        FIELD(double_after, vector, "double3", PURR_LAYOUT_DOUBLE, 3, -1),
        FIELD(double_after, retained, "double", PURR_LAYOUT_DOUBLE, 1, -1),
        FIELD(double_after, narrowed, "float", PURR_LAYOUT_FLOAT, 1, -1),
    };
    const purr_layout_type before_type = {"Numbers", sizeof(double_before), false, 7, before_fields, NULL};
    const purr_layout_type after_type = {"Numbers", sizeof(double_after), false, 7, after_fields, double_after_defaults};
    const purr_layout_place place = {0, 0, false};
    const purr_layout before = {.type_count = 1, .types = &before_type,
        .match = {.size = sizeof(double_before), .singleton_count = 1, .singletons = &place, .input = -1}};
    const purr_layout after = {.type_count = 1, .types = &after_type,
        .match = {.size = sizeof(double_after), .singleton_count = 1, .singletons = &place, .input = -1}};
    uint8_t packed[1024];
    const double_before header = {255, -123, INT64_C(5000000000), .125f, {1, 2, 3}, 1000000000.125, 123};
    purr_writer writer = {packed, sizeof packed, 0, false, false};
    purr_write_bytes(&writer, &header, sizeof header);
    purr_entities entities = {0};
    purr_entities_pack(&entities, &writer);
    purr_write_u32(&writer, 0);
    PURR_REQUIRE(!writer.overflow);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration migration;
    PURR_REQUIRE(purr_migrate_world(&before, &before.match, packed, writer.size, &after, &after.match,
                                   &bytes, &size, &migration));
    PURR_REQUIRE(size >= sizeof(double_after));
    double_after result;
    memcpy(&result, bytes, sizeof result);
    PURR_CHECK(result.small == 255 && result.count == -123 && result.large == 5000000000.0);
    PURR_CHECK(result.scalar == .125 && result.vector.x == 1 && result.vector.y == 2 && result.vector.z == 3);
    PURR_CHECK(result.retained == 1000000000.125 && result.narrowed == 7.0f);
    PURR_CHECK(purr_layout_fields_reset(&before, &after) == 1);
    free(bytes);
    purr_entities_free(&entities);
}

typedef struct aim_before { float yaw; int32_t steps; bool fire; uint8_t purr_pad[3]; } aim_before;
typedef struct aim_after { bool fire; uint8_t purr_pad[3]; float zoom, steps, yaw; } aim_after;

static void aim_defaults(void *value)
{
    *(aim_after *)value = (aim_after){.fire = false, .zoom = 2.5f, .steps = 7.0f, .yaw = 3.0f};
}

// The input another program set, for a build that lays its input out otherwise: its fields by name, the new ones as
// they're declared, and nothing of an input that's another, by its name
PURR_TEST(migrate_an_input_by_its_fields_names)
{
    static const purr_layout_field was[] = {
        FIELD(aim_before, yaw, "float", PURR_LAYOUT_FLOAT, 1, -1),
        FIELD(aim_before, steps, "int", PURR_LAYOUT_INT, 1, -1),
        FIELD(aim_before, fire, "bool", PURR_LAYOUT_PLAIN, 1, -1),
    };
    static const purr_layout_field is[] = {
        FIELD(aim_after, fire, "bool", PURR_LAYOUT_PLAIN, 1, -1),
        FIELD(aim_after, zoom, "float", PURR_LAYOUT_FLOAT, 1, -1),
        FIELD(aim_after, steps, "float", PURR_LAYOUT_FLOAT, 1, -1),
        FIELD(aim_after, yaw, "float", PURR_LAYOUT_FLOAT, 1, -1),
    };
    static const purr_layout_type old_type = {"Aim", sizeof(aim_before), false, 3, was, NULL};
    static purr_layout_type new_type = {"Aim", sizeof(aim_after), false, 4, is, aim_defaults};
    const purr_layout before = {.type_count = 1, .types = &old_type, .match = {.input = 0}};
    purr_layout after = {.type_count = 1, .types = &new_type, .match = {.input = 0}};
    const aim_before set = {.yaw = -12.5f, .steps = -4, .fire = true};
    aim_after got = {0};
    PURR_REQUIRE(purr_migrate_input(&before, 0, &set, &after, 0, &got));
    PURR_CHECK(got.fire && got.yaw == -12.5f && got.steps == -4.0f && got.zoom == 2.5f);

    aim_after untouched = {.yaw = 1.0f};
    new_type.name = "Look";
    PURR_CHECK(!purr_migrate_input(&before, 0, &set, &after, 0, &untouched));
    PURR_CHECK(!purr_migrate_input(&before, 0, &set, &after, -1, &untouched) && untouched.yaw == 1.0f);
    new_type.name = "Aim";
}

PURR_TEST(migrate_byte_fields_widen_and_keep_their_unsigned_value)
{
    const purr_layout_field before_fields[] = {
        FIELD(byte_before, a, "byte", PURR_LAYOUT_BYTE, 1, -1),
        FIELD(byte_before, b, "byte", PURR_LAYOUT_BYTE, 1, -1),
        FIELD(byte_before, c, "byte", PURR_LAYOUT_BYTE, 1, -1),
        FIELD(byte_before, keep, "byte", PURR_LAYOUT_BYTE, 1, -1),
        FIELD(byte_before, narrow, "int", PURR_LAYOUT_INT, 1, -1),
    };
    const purr_layout_field after_fields[] = {
        FIELD(byte_after, a, "int", PURR_LAYOUT_INT, 1, -1),
        FIELD(byte_after, b, "long", PURR_LAYOUT_LONG, 1, -1),
        FIELD(byte_after, c, "float", PURR_LAYOUT_FLOAT, 1, -1),
        FIELD(byte_after, keep, "byte", PURR_LAYOUT_BYTE, 1, -1),
        FIELD(byte_after, narrow, "byte", PURR_LAYOUT_BYTE, 1, -1),
    };
    const purr_layout_type before_type = {"Bytes", sizeof(byte_before), false, 5, before_fields, NULL};
    const purr_layout_type after_type = {"Bytes", sizeof(byte_after), false, 5, after_fields, byte_after_defaults};
    const purr_layout_place place = {0, 0, false};
    const purr_layout before = {.type_count = 1, .types = &before_type,
        .match = {.size = sizeof(byte_before), .singleton_count = 1, .singletons = &place, .input = -1}};
    const purr_layout after = {.type_count = 1, .types = &after_type,
        .match = {.size = sizeof(byte_after), .singleton_count = 1, .singletons = &place, .input = -1}};
    uint8_t packed[1024];
    const byte_before header = {255, 128, 200, 231, 77};
    purr_writer w = {packed, sizeof packed, 0, false, false};
    purr_write_bytes(&w, &header, sizeof header);
    purr_entities entities = {0};
    purr_entities_pack(&entities, &w);
    purr_write_u32(&w, 0); // Empty command queue.
    PURR_REQUIRE(!w.overflow);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration migration;
    PURR_REQUIRE(purr_migrate_world(&before, &before.match, packed, w.size, &after, &after.match,
                                   &bytes, &size, &migration));
    PURR_REQUIRE(size >= sizeof(byte_after));
    byte_after result;
    memcpy(&result, bytes, sizeof result);
    PURR_CHECK(result.a == 255 && result.b == 128 && result.c == 200.0f);
    PURR_CHECK(result.keep == 231 && result.narrow == 9);
    PURR_CHECK(purr_layout_fields_reset(&before, &after) == 1);
    purr_entities_free(&entities);
    free(bytes);
}

// A flags enum's value is any of its members together, so it's carried member by member, by name
typedef struct flags_before {
    int32_t sides, every, past, gone, joined, part, kind, back, back_both;
    uint8_t small;
} flags_before;

typedef struct flags_after {
    uint8_t part; // Narrower now, and somewhere else
    int32_t small, back_both, back, kind, joined, gone, past, every, sides;
} flags_after;

static void flags_after_defaults(void *value)
{
    memset(value, 0, sizeof(flags_after));
    ((flags_after *)value)->gone = 4;      // Sides.Bottom
    ((flags_after *)value)->part = 4;      // Pair.A
    ((flags_after *)value)->back = 2;      // Back.Z
    ((flags_after *)value)->back_both = 2;
}

PURR_TEST(migrate_carries_flags_member_by_member)
{
    // flags enum Sides { Left, Right, Top, All = Left | Right | Top }, Pair { A, BC = 6 }, Small : byte { Lo, Hi = 128 },
    // Back { X, Y }, and enum Kind { One, Two, Three }
    static const purr_layout_member old_sides[] = {{"Left", 1}, {"Right", 2}, {"Top", 4}, {"All", 7}};
    static const purr_layout_member old_pair[] = {{"A", 1}, {"BC", 6}};
    static const purr_layout_member old_small[] = {{"Lo", 1}, {"Hi", 128}};
    static const purr_layout_member old_back[] = {{"X", 1}, {"Y", 2}};
    static const purr_layout_member old_kind[] = {{"One", 0}, {"Two", 1}, {"Three", 2}};
    static const purr_layout_enum old_enums[] = {{"Sides", 4, 4, old_sides}, {"Pair", 2, 4, old_pair}, {"Small", 2, 4, old_small},
                                                  {"Back", 2, 4, old_back}, {"Kind", 3, 4, old_kind}};
    // flags enum Sides { Top, Left, Bottom, All = Top | Left | Bottom } (Right is gone, the others have other bits),
    // Pair { BC = 3, A }, Small { Hi, Lo = 0x100 } (an int now), Kind { One, Two, Three } (flags now), and enum
    // Back { Y, X, Z } (plain now)
    static const purr_layout_member new_sides[] = {{"Top", 1}, {"Left", 2}, {"Bottom", 4}, {"All", 7}};
    static const purr_layout_member new_pair[] = {{"BC", 3}, {"A", 4}};
    static const purr_layout_member new_small[] = {{"Hi", 1}, {"Lo", 0x100}};
    static const purr_layout_member new_back[] = {{"Y", 0}, {"X", 1}, {"Z", 2}};
    static const purr_layout_member new_kind[] = {{"One", 1}, {"Two", 2}, {"Three", 4}};
    static const purr_layout_enum new_enums[] = {{"Kind", 3, 4, new_kind}, {"Back", 3, 4, new_back}, {"Small", 2, 4, new_small},
                                                  {"Pair", 2, 4, new_pair}, {"Sides", 4, 4, new_sides}};
    const purr_layout_field before_fields[] = {
        FIELD(flags_before, sides, "Sides", PURR_LAYOUT_FLAGS, 0, 0),
        FIELD(flags_before, every, "Sides", PURR_LAYOUT_FLAGS, 0, 0),
        FIELD(flags_before, past, "Sides", PURR_LAYOUT_FLAGS, 0, 0),
        FIELD(flags_before, gone, "Sides", PURR_LAYOUT_FLAGS, 0, 0),
        FIELD(flags_before, joined, "Pair", PURR_LAYOUT_FLAGS, 0, 1),
        FIELD(flags_before, part, "Pair", PURR_LAYOUT_FLAGS, 0, 1),
        FIELD(flags_before, kind, "Kind", PURR_LAYOUT_ENUM, 0, 4),
        FIELD(flags_before, back, "Back", PURR_LAYOUT_FLAGS, 0, 3),
        FIELD(flags_before, back_both, "Back", PURR_LAYOUT_FLAGS, 0, 3),
        FIELD(flags_before, small, "Small", PURR_LAYOUT_FLAGS, 0, 2),
    };
    const purr_layout_field after_fields[] = {
        FIELD(flags_after, part, "Pair", PURR_LAYOUT_FLAGS, 0, 3),
        FIELD(flags_after, small, "Small", PURR_LAYOUT_FLAGS, 0, 2),
        FIELD(flags_after, back_both, "Back", PURR_LAYOUT_ENUM, 0, 1),
        FIELD(flags_after, back, "Back", PURR_LAYOUT_ENUM, 0, 1),
        FIELD(flags_after, kind, "Kind", PURR_LAYOUT_FLAGS, 0, 0),
        FIELD(flags_after, joined, "Pair", PURR_LAYOUT_FLAGS, 0, 3),
        FIELD(flags_after, gone, "Sides", PURR_LAYOUT_FLAGS, 0, 4),
        FIELD(flags_after, past, "Sides", PURR_LAYOUT_FLAGS, 0, 4),
        FIELD(flags_after, every, "Sides", PURR_LAYOUT_FLAGS, 0, 4),
        FIELD(flags_after, sides, "Sides", PURR_LAYOUT_FLAGS, 0, 4),
    };
    const purr_layout_type before_type = {"Walls", sizeof(flags_before), false, 10, before_fields, NULL};
    const purr_layout_type after_type = {"Walls", sizeof(flags_after), false, 10, after_fields, flags_after_defaults};
    const purr_layout_place place = {0, 0, false};
    const purr_layout before = {.type_count = 1, .types = &before_type, .enum_count = 5, .enums = old_enums,
        .match = {.size = sizeof(flags_before), .singleton_count = 1, .singletons = &place, .input = -1}};
    const purr_layout after = {.type_count = 1, .types = &after_type, .enum_count = 5, .enums = new_enums,
        .match = {.size = sizeof(flags_after), .singleton_count = 1, .singletons = &place, .input = -1}};
    uint8_t packed[1024];
    const flags_before header = {.sides = 1 | 4, .every = 7, .past = 1 | 4 | 64, .gone = 2, .joined = 7, .part = 2, .kind = 2,
                                 .back = 2, .back_both = 3, .small = 129};
    purr_writer w = {packed, sizeof packed, 0, false, false};
    purr_write_bytes(&w, &header, sizeof header);
    purr_entities entities = {0};
    purr_entities_pack(&entities, &w);
    purr_write_u32(&w, 0); // Empty command queue.
    PURR_REQUIRE(!w.overflow);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration migration;
    PURR_REQUIRE(purr_migrate_world(&before, &before.match, packed, w.size, &after, &after.match,
                                   &bytes, &size, &migration));
    PURR_REQUIRE(size >= sizeof(flags_after));
    flags_after result;
    memcpy(&result, bytes, sizeof result);
    PURR_CHECK(result.sides == (2 | 1)); // Left and Top, each by its name, at the bits they have now
    // Left, Right and Top were also the old All: what carries is the members it was made of that are still there,
    // and never the Bottom that the new All has
    PURR_CHECK(result.every == (2 | 1));
    PURR_CHECK(result.past == (2 | 1)); // A bit no member had is no member's now
    PURR_CHECK(result.gone == 0);       // Right alone: no member, which is not the field's default either
    PURR_CHECK(result.joined == 7);     // A, and BC: a member of several bits that no one-bit member names
    PURR_CHECK(result.part == 0);       // Half of BC is not BC
    PURR_CHECK(result.kind == 4);       // A plain enum's Three is the flags enum's Three
    PURR_CHECK(result.back == 0);       // Y alone, of flags that are a plain enum now, is its Y
    PURR_CHECK(result.back_both == 2);  // ...and X with Y is no one member: the field's default
    PURR_CHECK(result.small == 0x101);  // A byte's two members, in the int it is now
    purr_entities_free(&entities);
    free(bytes);
}

// ---------------------------------------------------------------------------
// The old build: enum Kind { A, B, C }; Ball, Tag and the scene Arena; Rules;
// the input In. Its archetypes: Ball; Ball and Tag; Arena; Tag. Each has the
// entity column, then the scene's, then its components' lanes: 4 bytes each.

enum { OLD_A, OLD_B, OLD_C };

typedef struct old_ball {
    int32_t hits;
    purr_float2 pos;
    int32_t kind;
    int32_t gone;
} old_ball;

typedef struct old_tag {
    int32_t v;
} old_tag;

typedef struct old_arena {
    int32_t size;
} old_arena;

typedef struct old_rules {
    int32_t lives;
    int32_t speed;
} old_rules;

typedef struct old_in {
    float move;
} old_in;

// The struct its world's bytes start with
typedef struct old_world {
    old_rules rules;
    old_in inputs[3];
    old_in previous[3];
} old_world;

static void old_ball_defaults(void *v)
{
    *(old_ball *)v = (old_ball){0};
}

static void old_tag_defaults(void *v)
{
    *(old_tag *)v = (old_tag){0};
}

static void old_arena_defaults(void *v)
{
    *(old_arena *)v = (old_arena){0};
}

static void old_rules_defaults(void *v)
{
    *(old_rules *)v = (old_rules){0};
}

static void old_in_defaults(void *v)
{
    *(old_in *)v = (old_in){0};
}

static const purr_layout_field old_ball_fields[] = {
    FIELD(old_ball, hits, "int", PURR_LAYOUT_INT, 1, -1),
    FIELD(old_ball, pos, "float2", PURR_LAYOUT_FLOAT, 2, -1),
    FIELD(old_ball, kind, "Kind", PURR_LAYOUT_ENUM, 0, 0),
    FIELD(old_ball, gone, "int", PURR_LAYOUT_INT, 1, -1),
};
static const purr_layout_field old_tag_fields[] = {FIELD(old_tag, v, "int", PURR_LAYOUT_INT, 1, -1)};
static const purr_layout_field old_arena_fields[] = {FIELD(old_arena, size, "int", PURR_LAYOUT_INT, 1, -1)};
static const purr_layout_field old_rules_fields[] = {
    FIELD(old_rules, lives, "int", PURR_LAYOUT_INT, 1, -1),
    FIELD(old_rules, speed, "int", PURR_LAYOUT_INT, 1, -1),
};
static const purr_layout_field old_in_fields[] = {FIELD(old_in, move, "float", PURR_LAYOUT_FLOAT, 1, -1)};

enum { OLD_BALL, OLD_TAG, OLD_ARENA, OLD_RULES, OLD_IN };
static const purr_layout_type old_types[] = {
    {"Ball", sizeof(old_ball), false, 4, old_ball_fields, old_ball_defaults},
    {"Tag", sizeof(old_tag), false, 1, old_tag_fields, old_tag_defaults},
    {"Arena", sizeof(old_arena), true, 1, old_arena_fields, old_arena_defaults},
    {"Rules", sizeof(old_rules), false, 2, old_rules_fields, old_rules_defaults},
    {"In", sizeof(old_in), false, 1, old_in_fields, old_in_defaults},
};

static const purr_layout_member old_kinds[] = {{"A", OLD_A}, {"B", OLD_B}, {"C", OLD_C}};
static const purr_layout_enum old_enums[] = {{"Kind", 3, 4, old_kinds}};

static const purr_layout_place old_balls_columns[] = {{OLD_BALL, 2, false}};
static const purr_layout_place old_tagged_columns[] = {{OLD_BALL, 2, false}, {OLD_TAG, 7, false}}; // Ball's 5 lanes, then Tag's
static const purr_layout_place old_arenas_columns[] = {{OLD_ARENA, 2, false}};
static const purr_layout_place old_tags_columns[] = {{OLD_TAG, 2, false}};
static const purr_layout_archetype old_archetypes[] = {
    {true, 1, old_balls_columns},
    {true, 2, old_tagged_columns},
    {true, 1, old_arenas_columns},
    {true, 1, old_tags_columns},
};
static const purr_layout_place old_singletons[] = {{OLD_RULES, offsetof(old_world, rules), false}};

static const purr_layout old_layout = {
    5, old_types, 1, old_enums,
    {sizeof(old_world), 1, old_singletons, 4, old_archetypes, OLD_IN, offsetof(old_world, inputs),
     offsetof(old_world, previous), 3, false, 0, NULL, 0, 0, 0, NULL, 0, NULL, 0, 0, 0, 0, false, false, {NULL}},
    {0},
    0, NULL, 0, NULL,
};

// ---------------------------------------------------------------------------
// The new build: enum Kind : byte { C, A }, without B. Ball's fields moved, hits
// is a float, gone an int2, and extra is new; Tag is gone. Rules has a new field,
// lives is a long and speed is a float. The input has jump. Its archetypes:
// Arena; Ball.

enum { NEW_C, NEW_A };

typedef struct new_ball {
    purr_float2 pos;
    float hits;
    uint8_t kind; // Kind is a byte now
    uint8_t padding[3];
    purr_float3 extra;
    purr_int2 gone;
} new_ball;

typedef struct new_arena {
    int32_t size;
} new_arena;

typedef struct new_rules {
    int32_t added;
    int64_t lives; // A long now: the int converts
    float speed;
} new_rules;

typedef struct new_in {
    float move;
    float jump;
} new_in;

typedef struct new_world {
    uint32_t unused; // The singletons and inputs needn't come first
    new_rules rules;
    new_in inputs[3];
    new_in previous[3];
} new_world;

static void new_ball_defaults(void *v)
{
    *(new_ball *)v = (new_ball){.kind = NEW_A, .extra = {7.0f, 7.0f, 7.0f}};
}

static void new_arena_defaults(void *v)
{
    *(new_arena *)v = (new_arena){0};
}

static void new_rules_defaults(void *v)
{
    *(new_rules *)v = (new_rules){.added = 3, .lives = 1};
}

static void new_in_defaults(void *v)
{
    *(new_in *)v = (new_in){.jump = 1.0f};
}

static const purr_layout_field new_ball_fields[] = {
    FIELD(new_ball, pos, "float2", PURR_LAYOUT_FLOAT, 2, -1),
    FIELD(new_ball, hits, "float", PURR_LAYOUT_FLOAT, 1, -1),
    FIELD(new_ball, kind, "Kind", PURR_LAYOUT_ENUM, 0, 0),
    FIELD(new_ball, extra, "float3", PURR_LAYOUT_FLOAT, 3, -1),
    FIELD(new_ball, gone, "int2", PURR_LAYOUT_INT, 2, -1),
};
static const purr_layout_field new_arena_fields[] = {FIELD(new_arena, size, "int", PURR_LAYOUT_INT, 1, -1)};
static const purr_layout_field new_rules_fields[] = {
    FIELD(new_rules, added, "int", PURR_LAYOUT_INT, 1, -1),
    FIELD(new_rules, lives, "long", PURR_LAYOUT_LONG, 1, -1),
    FIELD(new_rules, speed, "float", PURR_LAYOUT_FLOAT, 1, -1),
};
static const purr_layout_field new_in_fields[] = {
    FIELD(new_in, move, "float", PURR_LAYOUT_FLOAT, 1, -1),
    FIELD(new_in, jump, "float", PURR_LAYOUT_FLOAT, 1, -1),
};

enum { NEW_ARENA, NEW_BALL, NEW_RULES, NEW_IN };
static const purr_layout_type new_types[] = {
    {"Arena", sizeof(new_arena), true, 1, new_arena_fields, new_arena_defaults},
    {"Ball", sizeof(new_ball), false, 5, new_ball_fields, new_ball_defaults},
    {"Rules", sizeof(new_rules), false, 3, new_rules_fields, new_rules_defaults},
    {"In", sizeof(new_in), false, 2, new_in_fields, new_in_defaults},
};

static const purr_layout_member new_kinds[] = {{"C", NEW_C}, {"A", NEW_A}};
static const purr_layout_enum new_enums[] = {{"Kind", 2, 4, new_kinds}};

static const purr_layout_place new_arenas_columns[] = {{NEW_ARENA, 2, false}};
static const purr_layout_place new_balls_columns[] = {{NEW_BALL, 2, false}};
static const purr_layout_archetype new_archetypes[] = {
    {true, 1, new_arenas_columns},
    {true, 1, new_balls_columns},
};
static const purr_layout_place new_singletons[] = {{NEW_RULES, offsetof(new_world, rules), false}};

#define NEW_MATCH(archetypes, count)                                                                                \
    {sizeof(new_world), 1, new_singletons, count, archetypes, NEW_IN, offsetof(new_world, inputs),                  \
     offsetof(new_world, previous), 3, false, 0, NULL, 0, 0, 0, NULL, 0, NULL, 0, 0, 0, 0, false, false, {NULL}}

static const purr_layout new_layout = {4, new_types, 1, new_enums, NEW_MATCH(new_archetypes, 2), {0}, 0, NULL, 0, NULL};

// The same, but the scene Arena is gone: its type and its storage.
static const purr_layout no_arena_layout = {4, new_types, 1, new_enums, NEW_MATCH(new_archetypes + 1, 1), {0}, 0, NULL, 0, NULL};

// ---------------------------------------------------------------------------

typedef struct old_match {
    uint8_t *bytes;
    uint32_t size;
    uint32_t slots; // Its entity table's
    purr_entity arena, ball1, ball2, tag_only;
} old_match;

// An archetype's rows: its count, then its columns, one after another: the
// entities, their scenes, then each component's lanes.
static void put_rows(purr_writer *w, const uint32_t count, const purr_entity *entities, const purr_entity *scenes,
                     const void *const *components, const uint32_t *sizes, const uint32_t component_count)
{
    purr_write_u32(w, count);
    purr_write_bytes(w, entities, count * (uint32_t)sizeof(purr_entity));
    purr_write_bytes(w, scenes, count * (uint32_t)sizeof(purr_entity));
    for (uint32_t i = 0; i < component_count; i++) {
        const uint32_t width = purr_lane_width(sizes[i]);
        for (uint32_t k = 0; k < sizes[i] / width; k++) {
            for (uint32_t row = 0; row < count; row++) {
                purr_write_bytes(w, (const uint8_t *)components[i] + row * sizes[i] + k * width, width);
            }
        }
    }
}

// An arena with two balls in it, one of them tagged, and an entity that only
// has a tag: its components can't be together in the new build. `waiting` is
// how many changes are waiting to be applied.
static old_match make_old(const uint32_t waiting)
{
    old_match m = {0};
    purr_entities entities = {0};
    const purr_entity gone = purr_entity_create(&entities); // A slot that's free again
    purr_entity_destroy(&entities, gone);
    m.arena = purr_entity_create(&entities);
    purr_entity_set_location(&entities, m.arena, (purr_location){2, 0});
    m.ball1 = purr_entity_create(&entities);
    purr_entity_set_location(&entities, m.ball1, (purr_location){0, 0});
    m.ball2 = purr_entity_create(&entities);
    purr_entity_set_location(&entities, m.ball2, (purr_location){1, 0});
    m.tag_only = purr_entity_create(&entities);
    purr_entity_set_location(&entities, m.tag_only, (purr_location){3, 0});

    old_world header = {.rules = {.lives = 2, .speed = 3}};
    for (int i = 0; i < 3; i++) {
        header.inputs[i].move = (float)i + 0.5f;
        header.previous[i].move = (float)i;
    }
    m.bytes = calloc(1, 4096);
    purr_writer w = {m.bytes, 4096, 0, false, false};
    purr_write_bytes(&w, &header, sizeof header);
    purr_entities_pack(&entities, &w);
    const purr_entity none = {0};
    const old_ball ball1 = {3, {1.0f, 2.0f}, OLD_C, 5};
    const old_ball ball2 = {4, {3.0f, 4.0f}, OLD_B, 6};
    const old_tag tag2 = {8};
    const old_tag tag_only = {1};
    const old_arena arena = {9};
    const uint32_t ball_size[] = {sizeof(old_ball), sizeof(old_tag)};
    put_rows(&w, 1, &m.ball1, &m.arena, (const void *[]){&ball1}, ball_size, 1);
    put_rows(&w, 1, &m.ball2, &m.arena, (const void *[]){&ball2, &tag2}, ball_size, 2);
    put_rows(&w, 1, &m.arena, &m.arena, (const void *[]){&arena}, (const uint32_t[]){sizeof(old_arena)}, 1);
    put_rows(&w, 1, &m.tag_only, &none, (const void *[]){&tag_only}, (const uint32_t[]){sizeof(old_tag)}, 1);
    purr_write_u32(&w, waiting);
    m.size = w.size;
    m.slots = entities.next_unused;
    purr_entities_free(&entities);
    return m;
}

static bool same_entity(const purr_entity a, const purr_entity b)
{
    return purr_entity_equal(a, b);
}

// A table of the new world's bytes: its count, where its entities' and
// scenes' columns start, and its components, gathered from their lanes.
typedef struct new_rows {
    uint32_t count;
    const purr_entity *entities;
    const purr_entity *scenes;
    uint8_t values[128];
} new_rows;

static new_rows read_rows(purr_reader *r, const uint32_t value_size)
{
    new_rows rows = {purr_read_u32(r), NULL, NULL, {0}};
    rows.entities = (const purr_entity *)purr_read_bytes(r, rows.count * (uint32_t)sizeof(purr_entity));
    rows.scenes = (const purr_entity *)purr_read_bytes(r, rows.count * (uint32_t)sizeof(purr_entity));
    const uint32_t width = purr_lane_width(value_size);
    const bool fits = rows.count * value_size <= sizeof rows.values;
    for (uint32_t k = 0; k < value_size / width; k++) {
        const uint8_t *lane = purr_read_bytes(r, rows.count * width);
        for (uint32_t row = 0; fits && lane && row < rows.count; row++) {
            memcpy(rows.values + row * value_size + k * width, lane + row * width, width);
        }
    }
    PURR_CHECK(fits);
    return rows;
}

PURR_TEST(migrate_carries_a_world_over_by_name)
{
    const old_match old = make_old(0);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration m;
    PURR_REQUIRE(purr_migrate_world(&old_layout, &old_layout.match, old.bytes, old.size, &new_layout, &new_layout.match,
                                    &bytes, &size, &m));
    PURR_CHECK(m.failed[0] == '\0');
    PURR_CHECK(m.entities_dropped == 1); // The one with only a tag

    // The new world's bytes: its struct, its entities, then Arena's rows and Ball's
    PURR_REQUIRE(size >= sizeof(new_world));
    new_world n;
    memcpy(&n, bytes, sizeof n);
    purr_reader r = {bytes, size, sizeof n, false};
    purr_entities entities = {0};
    PURR_REQUIRE(purr_entities_unpack(&entities, &r));
    const new_rows arenas = read_rows(&r, sizeof(new_arena));
    const new_rows balls = read_rows(&r, sizeof(new_ball));
    PURR_CHECK(purr_read_u32(&r) == 0); // No changes waiting
    PURR_REQUIRE(!r.failed && r.at == size);

    // Entities keep their IDs; the tagged ball moved in with the other
    PURR_REQUIRE(arenas.count == 1);
    PURR_CHECK(same_entity(arenas.entities[0], old.arena) && same_entity(arenas.scenes[0], old.arena));
    new_arena a;
    memcpy(&a, arenas.values, sizeof a);
    PURR_CHECK(a.size == 9);
    PURR_REQUIRE(balls.count == 2);
    PURR_CHECK(same_entity(balls.entities[0], old.ball1) && same_entity(balls.entities[1], old.ball2));
    PURR_CHECK(same_entity(balls.scenes[0], old.arena) && same_entity(balls.scenes[1], old.arena));
    const purr_location l1 = purr_entity_location(&entities, old.ball1);
    const purr_location l2 = purr_entity_location(&entities, old.ball2);
    const purr_location la = purr_entity_location(&entities, old.arena);
    PURR_CHECK(l1.archetype == 1 && l1.row == 0 && l2.archetype == 1 && l2.row == 1);
    PURR_CHECK(la.archetype == 0 && la.row == 0);
    PURR_CHECK(!purr_entity_alive(&entities, old.tag_only));
    PURR_CHECK(entities.next_unused == old.slots);

    // Fields by name: moved, converted, by the member's name, new, and reset
    new_ball b[2];
    memcpy(b, balls.values, sizeof b);
    PURR_CHECK(b[0].pos.x == 1.0f && b[0].pos.y == 2.0f && b[0].hits == 3.0f);
    PURR_CHECK(b[1].pos.x == 3.0f && b[1].pos.y == 4.0f && b[1].hits == 4.0f);
    PURR_CHECK(b[0].kind == NEW_C); // C is still there, as another number
    PURR_CHECK(b[1].kind == NEW_A); // B is gone: the default
    PURR_CHECK(b[0].extra.x == 7.0f && b[0].extra.z == 7.0f);
    PURR_CHECK(b[0].gone.x == 0 && b[0].gone.y == 0); // int to int2 doesn't convert

    // Singletons and inputs the same way
    PURR_CHECK(n.rules.lives == 2 && n.rules.speed == 3.0f && n.rules.added == 3);
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(n.inputs[i].move == (float)i + 0.5f && n.inputs[i].jump == 1.0f);
        PURR_CHECK(n.previous[i].move == (float)i && n.previous[i].jump == 1.0f);
    }
    PURR_CHECK(purr_layout_fields_reset(&old_layout, &new_layout) == 1); // Ball.gone
    purr_entities_free(&entities);
    free(old.bytes);
    free(bytes);
}

PURR_TEST(migrate_refuses_a_world_whose_scene_is_gone)
{
    const old_match old = make_old(0);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration m;
    PURR_CHECK(!purr_migrate_world(&old_layout, &old_layout.match, old.bytes, old.size, &no_arena_layout,
                                   &no_arena_layout.match, &bytes, &size, &m));
    PURR_CHECK(strstr(m.failed, "Arena") != NULL);
    PURR_CHECK(bytes == NULL);
    free(old.bytes);
}

// Forced (a checkpoint loaded anyway), the scene's entity and every entity in it are dropped, and the rest carried
PURR_TEST(migrate_forced_drops_the_entities_of_a_scene_thats_gone)
{
    const old_match old = make_old(0);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration m;
    PURR_CHECK(purr_migrate_world_forced(&old_layout, &old_layout.match, old.bytes, old.size, &no_arena_layout,
                                         &no_arena_layout.match, &bytes, &size, &m));
    PURR_CHECK(strcmp(m.scene_dropped, "Arena") == 0);
    PURR_CHECK(m.failed[0] == '\0');
    // The arena, both balls in it, and the entity whose only component (Tag) is gone
    PURR_CHECK(m.entities_dropped == 4);
    // The new world: its header, then its entities, none of them alive, and no rows
    purr_reader r = {bytes, size, no_arena_layout.match.size, false};
    purr_entities entities = {0};
    PURR_CHECK(purr_entities_unpack(&entities, &r));
    PURR_CHECK(!purr_entity_alive(&entities, old.ball1) && !purr_entity_alive(&entities, old.arena));
    PURR_CHECK(purr_read_u32(&r) == 0);
    purr_entities_free(&entities);
    free(bytes);
    free(old.bytes);
}

// An entity keeps the Transform its prefab offers only where its build's code can reach it, and a build's layout
// says of each such entity whether it makes it with one and without (purr/layout.h, purr_layout_offered). A world
// carries over only to a build that makes each of them as the old build could have: one made without can't be
// given its Transform back, and one made with it has nowhere to go where the new build makes none like it.
static bool carries_offered(const purr_layout *before, const purr_layout_offered *now, const uint32_t count, const bool local,
                            const bool forced, purr_migration *m)
{
    typedef struct header { uint64_t padding[2]; } header;
    purr_layout after = {.match = {.size = sizeof(header), .input = -1}, .local = {.size = sizeof(header), .input = -1},
                         .offered_count = count, .offered = now};
    uint8_t bytes[64] = {0};
    purr_writer writer = {bytes, sizeof bytes, sizeof(header), false, false};
    purr_entities empty = {0};
    purr_entities_pack(&empty, &writer);
    purr_write_u32(&writer, 0); // No queued changes
    PURR_CHECK(!writer.overflow);
    void *carried = NULL;
    uint32_t size = 0;
    const purr_layout_world *from = local ? &before->local : &before->match, *to = local ? &after.local : &after.match;
    const bool ok = forced ? purr_migrate_world_forced(before, from, bytes, writer.size, &after, to, &carried, &size, m)
                           : purr_migrate_world(before, from, bytes, writer.size, &after, to, &carried, &size, m);
    PURR_CHECK(ok == (carried != NULL) && ok == (m->failed[0] == '\0'));
    free(carried);
    return ok;
}

PURR_TEST(migrate_refuses_a_world_whose_offered_transforms_the_new_build_keeps_otherwise)
{
    typedef struct header { uint64_t padding[2]; } header;
    // In the order of their names: with one, without, both ways at different Spawns, and the local world's
    const purr_layout_offered was[] = {{"Cart", true, false}, {"Cart.Tarp", false, true}, {"Rock", true, true},
                                       {"Sign", false, true}, {"local Flare", false, true}};
    const purr_layout before = {.match = {.size = sizeof(header), .input = -1}, .local = {.size = sizeof(header), .input = -1},
                                .offered_count = 5, .offered = was};
    purr_migration m;
    // The same build, and one that says nothing of them
    PURR_CHECK(carries_offered(&before, was, 5, false, false, &m));
    PURR_CHECK(carries_offered(&before, was, 5, true, false, &m));
    PURR_CHECK(carries_offered(&before, NULL, 0, false, false, &m));
    // Entities the old build had none of, one it had that's gone, and one more way to make each: every entity of
    // the old world is as some Spawn of the new build makes it
    const purr_layout_offered more[] = {{"Apple", true, false}, {"Cart", true, true}, {"Cart.Tarp", true, true}, {"Rock", true, true},
                                        {"Tree", false, true}, {"local Flare", true, true}};
    PURR_CHECK(carries_offered(&before, more, 6, false, false, &m));
    PURR_CHECK(carries_offered(&before, more, 6, true, false, &m));
    // The new build's code reaches a Transform the old build's entities were made without
    const purr_layout_offered reached[] = {{"Cart", true, false}, {"Cart.Tarp", true, false}, {"Rock", true, true},
                                           {"Sign", false, true}, {"local Flare", false, true}};
    PURR_CHECK(!carries_offered(&before, reached, 5, false, false, &m));
    PURR_CHECK(strstr(m.failed, "uses the Transform of Cart.Tarp, but the old build's entities don't have one") != NULL);
    // ...one of the two ways it made an entity is gone
    const purr_layout_offered always[] = {{"Cart", true, false}, {"Cart.Tarp", false, true}, {"Rock", true, false},
                                          {"Sign", false, true}, {"local Flare", false, true}};
    PURR_CHECK(!carries_offered(&before, always, 5, false, false, &m));
    PURR_CHECK(strstr(m.failed, "uses the Transform of Rock, but") != NULL);
    // ...and it no longer reaches one they have
    const purr_layout_offered unreached[] = {{"Cart", false, true}, {"Cart.Tarp", false, true}, {"Rock", true, true},
                                             {"Sign", false, true}, {"local Flare", false, true}};
    PURR_CHECK(!carries_offered(&before, unreached, 5, false, false, &m));
    PURR_CHECK(strstr(m.failed, "doesn't use the Transform of Cart, but the old build's entities have one") != NULL);
    const purr_layout_offered never[] = {{"Cart", true, false}, {"Cart.Tarp", false, true}, {"Rock", false, true},
                                         {"Sign", false, true}, {"local Flare", false, true}};
    PURR_CHECK(!carries_offered(&before, never, 5, false, false, &m));
    PURR_CHECK(strstr(m.failed, "doesn't use the Transform of Rock, but") != NULL);
    // Each world by its own entities: the match's carries where the local world's differ, and the local world doesn't
    const purr_layout_offered flared[] = {{"Cart", true, false}, {"Cart.Tarp", false, true}, {"Rock", true, true},
                                          {"Sign", false, true}, {"local Flare", true, false}};
    PURR_CHECK(carries_offered(&before, flared, 5, false, false, &m));
    PURR_CHECK(!carries_offered(&before, flared, 5, true, false, &m));
    PURR_CHECK(strstr(m.failed, "uses the Transform of Flare, but") != NULL);
    PURR_CHECK(!carries_offered(&before, reached, 5, false, false, &m) && carries_offered(&before, reached, 5, true, false, &m));
    // Forced (a checkpoint loaded anyway), the world is taken as it's found
    PURR_CHECK(carries_offered(&before, reached, 5, false, true, &m));

    // What a packed layout says of them is what the build said, wherever it goes
    uint32_t size = 0;
    void *packed = purr_layout_pack(&before, &size);
    PURR_REQUIRE(packed != NULL);
    void *elsewhere = malloc(size);
    memcpy(elsewhere, packed, size);
    memset(packed, 0xAB, size);
    const purr_layout *unpacked = purr_layout_unpack(elsewhere, size);
    PURR_REQUIRE(unpacked != NULL && unpacked->offered_count == 5);
    for (uint32_t i = 0; i < 5; i++) {
        PURR_CHECK(strcmp(unpacked->offered[i].name, was[i].name) == 0);
        PURR_CHECK(unpacked->offered[i].kept == was[i].kept && unpacked->offered[i].dropped == was[i].dropped);
    }
    PURR_CHECK(carries_offered(unpacked, was, 5, false, false, &m));
    PURR_CHECK(!carries_offered(unpacked, reached, 5, false, false, &m));
    PURR_CHECK(strstr(m.failed, "Cart.Tarp") != NULL);
    // A list that ends outside the block isn't read
    void *cut = purr_layout_pack(&before, &size);
    PURR_REQUIRE(cut != NULL);
    ((purr_layout *)cut)->offered_count = UINT32_MAX;
    PURR_CHECK(purr_layout_unpack(cut, size) == NULL);
    free(cut);
    free(packed);
    free(elsewhere);
}

PURR_TEST(migrate_refuses_a_world_with_changes_waiting)
{
    const old_match old = make_old(1);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration m;
    PURR_CHECK(!purr_migrate_world(&old_layout, &old_layout.match, old.bytes, old.size, &new_layout, &new_layout.match,
                                   &bytes, &size, &m));
    PURR_CHECK(m.failed[0] != '\0');
    free(old.bytes);
}

PURR_TEST(migrate_refuses_bytes_that_arent_a_world)
{
    const old_match old = make_old(0);
    void *bytes = NULL;
    uint32_t size = 0;
    purr_migration m;
    PURR_CHECK(!purr_migrate_world(&old_layout, &old_layout.match, old.bytes, old.size - 3u, &new_layout,
                                   &new_layout.match, &bytes, &size, &m));
    PURR_CHECK(m.failed[0] != '\0');
    free(old.bytes);
}

// ---------------------------------------------------------------------------
// The layout purrc describes

static const purr_layout_type *type_named(const purr_layout *l, const char *name)
{
    for (uint32_t i = 0; i < l->type_count; i++) {
        if (strcmp(l->types[i].name, name) == 0) return &l->types[i];
    }
    return NULL;
}

// The entity whose Unit is named `name`, or the null entity.
static purr_entity unit_named(const purr_world *w, const char *name)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Unit(w, e)) continue;
        const purr_str text = purr_text_read(&w->heap, purr_get_Unit(w, e).name);
        if (text.bytes == (int32_t)strlen(name) && memcmp(text.ptr, name, strlen(name)) == 0) return e;
    }
    return (purr_entity){0};
}

// A world's bytes, in a block of their own.
static uint8_t *world_bytes(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    purr_world_pack(w, bytes, *size);
    return bytes;
}

// `w`, carried over from `from` (a layout of the same game, by another name)
// to the game's own layout, into `copy`.
static bool carry(const purr_layout *from, const purr_world *w, purr_world *copy, purr_migration *m)
{
    const purr_layout *l = &purr_game_layout;
    uint32_t size;
    uint8_t *bytes = world_bytes(w, &size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    bool ok = purr_migrate_world(from, &from->match, bytes, size, l, &l->match, &carried, &carried_size, m);
    ok = ok && purr_world_unpack(copy, carried, carried_size);
    free(bytes);
    free(carried);
    return ok;
}

// Whether two worlds hold the same, as their bytes and hashes.
static bool same(const purr_world *a, const purr_world *b)
{
    uint32_t a_size;
    uint32_t b_size;
    uint8_t *x = world_bytes(a, &a_size);
    uint8_t *y = world_bytes(b, &b_size);
    const bool equal = a_size == b_size && memcmp(x, y, a_size) == 0;
    free(x);
    free(y);
    return equal && purr_world_hash(a) == purr_world_hash(b);
}

PURR_TEST(migrate_a_game_to_its_own_layout_changes_nothing)
{
    const purr_layout *l = &purr_game_layout;
    purr_world *w = calloc(1, sizeof *w);
    purr_world *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_set_input(w, purr_player_from_index(0), (Controls){.move = {0.5f, -1.0f}});
    purr_world_tick(w);
    purr_migration m;
    PURR_REQUIRE(carry(l, w, copy, &m));
    PURR_CHECK(m.entities_dropped == 0);
    PURR_CHECK(same(w, copy));

    purr_local *local = calloc(1, sizeof *local);
    purr_local *local_copy = calloc(1, sizeof *local_copy);
    purr_local_init(local);
    const uint32_t size = purr_local_pack(local, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_local_pack(local, bytes, size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    PURR_REQUIRE(purr_migrate_world(l, &l->local, bytes, size, l, &l->local, &carried, &carried_size, &m));
    PURR_CHECK(carried_size == size && memcmp(carried, bytes, size) == 0);
    PURR_CHECK(purr_local_unpack(local_copy, carried, carried_size));
    PURR_CHECK(purr_layout_fields_reset(l, l) == 0);
    free(bytes);
    free(carried);
    purr_world_free(w);
    purr_world_free(copy);
    purr_local_free(local);
    purr_local_free(local_copy);
    free(w);
    free(copy);
    free(local);
    free(local_copy);
}

// A waiting task carries over to a build where its code and its frame are the
// same, and is dropped where they aren't.
PURR_TEST(migrate_carries_waiting_tasks_whose_code_is_the_same)
{
    const purr_layout *l = &purr_game_layout;
    PURR_REQUIRE(l->match.task_count == 1 && l->local.task_count == 1);
    purr_world *w = calloc(1, sizeof *w);
    purr_world *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_tick(w);
    PURR_REQUIRE(w->purr_tasks_handler_Wander.count == 2);
    purr_migration m;
    PURR_REQUIRE(carry(l, w, copy, &m));
    PURR_CHECK(m.tasks_dropped == 0 && m.tasks_named[0] == 0);
    PURR_CHECK(same(w, copy));
    purr_intake_counts counts;
    PURR_REQUIRE(purr_world_intake(copy, &counts));
    PURR_CHECK(counts.out == counts.named + counts.waiting);
    // They go on the same in both
    for (int i = 0; i < 40; i++) {
        purr_world_tick(w);
        purr_world_tick(copy);
    }
    PURR_CHECK(same(w, copy));
    PURR_CHECK(!purr_entity_is_null(unit_named(copy, "first!")));

    // From a build where Wander's code was different
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_tick(w);
    purr_layout_tasks other = l->match.tasks[0];
    other.name = "Wander 0000000000000000";
    purr_layout changed = *l;
    changed.match.tasks = &other;
    PURR_REQUIRE(carry(&changed, w, copy, &m));
    PURR_CHECK(m.tasks_dropped == 2);
    PURR_CHECK(strcmp(m.tasks_named, "Wander") == 0); // Whose they were, for what a reload says
    PURR_CHECK(copy->purr_tasks_handler_Wander.count == 0);
    PURR_CHECK(copy->purr_task_order == w->purr_task_order); // The order goes on all the same
    PURR_REQUIRE(purr_world_intake(copy, &counts));
    const uint64_t unnamed = counts.out - counts.named - counts.waiting;
    printf("Wander: %u tasks dropped, %llu heap blocks without owners\n", (unsigned)m.tasks_dropped,
           (unsigned long long)unnamed);
    PURR_CHECK(unnamed == 0);
    PURR_CHECK(purr_world_hash(copy) == UINT64_C(0x7905bb5184b6538e));
    // Two surviving fields claiming one block must refuse the migration before any block is reclaimed.
    // A refused attempt leaves both the input world and the last successful destination intact.
    const purr_entity first = unit_named(w, "first");
    const purr_entity second = unit_named(w, "unit");
    PURR_REQUIRE(!purr_entity_is_null(first) && !purr_entity_is_null(second));
    Unit invalid = purr_get_Unit(w, second);
    invalid.name = purr_get_Unit(w, first).name;
    PURR_REQUIRE(purr_set_Unit(w, second, invalid));
    const uint64_t before = purr_world_hash(w);
    PURR_CHECK(!carry(&changed, w, copy, &m) && m.failed[0]);
    PURR_CHECK(purr_world_hash(w) == before && purr_world_hash(copy) == UINT64_C(0x7905bb5184b6538e));

    // Local tasks, and the frames they count
    static purr_views views;
    purr_local *local = calloc(1, sizeof *local);
    purr_local *local_copy = calloc(1, sizeof *local_copy);
    purr_local_init(local);
    for (int i = 0; i < 3; i++) purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    PURR_REQUIRE(local->purr_tasks_function_Blink.count == 1);
    const uint32_t size = purr_local_pack(local, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_local_pack(local, bytes, size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    PURR_REQUIRE(purr_migrate_world(l, &l->local, bytes, size, l, &l->local, &carried, &carried_size, &m));
    PURR_CHECK(m.tasks_dropped == 0);
    PURR_REQUIRE(purr_local_unpack(local_copy, carried, carried_size));
    PURR_CHECK(local_copy->purr_frames == 3 && local_copy->purr_tasks_function_Blink.count == 1);
    for (int i = 0; i < 7; i++) purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, local_copy, &views);
    PURR_CHECK(local_copy->Menu.shown == 0);
    purr_frame(NULL, NULL, 1.0f, NULL, NULL, 1.0f, local_copy, &views); // Frame 10: it started in frame 0
    PURR_CHECK(local_copy->Menu.shown == 1);
    free(bytes);
    free(carried);
    purr_local_free(local);
    purr_local_free(local_copy);
    free(local);
    free(local_copy);
    purr_world_free(w);
    purr_world_free(copy);
    free(w);
    free(copy);
}

PURR_TEST(migrate_a_games_defaults_are_its_declared_ones)
{
    const purr_layout_type *t = type_named(&purr_game_layout, "Unit");
    PURR_REQUIRE(t != NULL);
    PURR_REQUIRE(t->size == sizeof(Unit));
    Unit u;
    memset(&u, 0xFF, sizeof u);
    const uint64_t mark = purr_scratch_mark();
    t->defaults(&u);
    PURR_CHECK(purr_scratch_mark() == mark); // The borrowed default text is gone again
    PURR_CHECK(u.position.x == 0.0f && u.position.y == 0.0f);
    PURR_CHECK(u.mode == Mode_Run);
    PURR_CHECK(u.stats.level == 2 && u.stats.speed == 1.5f);
    PURR_CHECK(u.name.at == 0); // Text starts empty
    PURR_CHECK(purr_entity_is_null(u.target));
    const purr_layout_type *score = type_named(&purr_game_layout, "Score");
    PURR_REQUIRE(score != NULL);
    Score s;
    score->defaults(&s);
    PURR_CHECK(s.points == 10);
}

// Where each build is a program of its own (the web), the old one packs its
// layout for the next: unpacked in another block, it carries a world over the
// same.
PURR_TEST(migrate_a_packed_layout_works_where_it_goes)
{
    const purr_layout *l = &purr_game_layout;
    uint32_t size = 0;
    void *packed = purr_layout_pack(l, &size);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_layout_unpack((uint8_t *)packed + 1, size - 1u) == NULL);
    void *elsewhere = malloc(size);
    memcpy(elsewhere, packed, size);
    // Both flags used to be padding. Neither can turn a file offset into a live function binding.
    ((purr_layout *)elsewhere)->match.bound = true;
    ((purr_layout *)elsewhere)->local.bound = true;
    const purr_layout *unpacked = purr_layout_unpack(elsewhere, size);
    PURR_REQUIRE(unpacked != NULL);
    PURR_CHECK(unpacked->type_count == l->type_count && unpacked->enum_count == l->enum_count);
    PURR_CHECK(strcmp(unpacked->types[0].name, l->types[0].name) == 0);
    PURR_CHECK(unpacked->types[0].defaults == NULL);
    PURR_CHECK(!unpacked->match.bound && !unpacked->local.bound);
    uint32_t again_size = 0;
    void *again = purr_layout_pack(unpacked, &again_size);
    PURR_REQUIRE(again != NULL);
    PURR_CHECK(again_size == size && memcmp(again, packed, size) == 0);
    free(again);
    memset(packed, 0xAB, size); // Nothing may point back into the first block

    purr_world *w = calloc(1, sizeof *w);
    purr_world *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    purr_world_tick(w);
    purr_migration m;
    PURR_REQUIRE(carry(unpacked, w, copy, &m));
    PURR_CHECK(same(w, copy));
    PURR_CHECK(purr_layout_fields_reset(unpacked, l) == 0);

    PURR_CHECK(purr_layout_unpack(elsewhere, 8) == NULL); // Too small to be one
    free(packed);
    free(elsewhere);
    purr_world_free(w);
    purr_world_free(copy);
    free(w);
    free(copy);
}

// This machine's mind `was`, carried over from `from`
static Mind carried_mind(const purr_layout *from, const Mind was)
{
    const purr_layout *l = &purr_game_layout;
    purr_local *local = calloc(1, sizeof *local);
    purr_local_init(local);
    local->Brain.mind = was;
    const uint32_t size = purr_local_pack(local, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_local_pack(local, bytes, size);
    purr_local_free(local);
    void *carried = NULL;
    uint32_t carried_size = 0;
    purr_migration m;
    const bool ok = purr_migrate_world(from, &from->local, bytes, size, l, &l->local, &carried, &carried_size, &m)
                 && purr_local_unpack(local, carried, carried_size);
    PURR_CHECK(ok);
    const Mind is = ok ? local->Brain.mind : (Mind){.kind = -1};
    if (ok) purr_local_free(local);
    free(local);
    free(bytes);
    free(carried);
    return is;
}

// A struct's `[Kind("Hunt", "Wander")]` is one of those, by its name: a build with another before them numbers them on
PURR_TEST(migrate_carries_a_kind_by_its_name)
{
    const purr_layout *l = &purr_game_layout;
    static const purr_layout_member numbered[] = {{"", 0}, {"Flee", 1}, {"Hunt", 2}, {"Wander", 3}};
    int32_t mind = -1;
    for (uint32_t i = 0; i < l->type_count; i++) if (strcmp(l->types[i].name, "Mind") == 0) mind = (int32_t)i;
    PURR_REQUIRE(mind >= 0);
    const purr_layout_field *kind = &l->types[mind].fields[0];
    PURR_REQUIRE(kind->kind == PURR_LAYOUT_ENUM && kind->decl >= 0 && (uint32_t)kind->decl < l->enum_count);
    PURR_REQUIRE(l->enums[kind->decl].member_count == 3 && strcmp(l->enums[kind->decl].members[2].name, "Wander") == 0);

    purr_layout_enum *enums = malloc(l->enum_count * sizeof *enums);
    memcpy(enums, l->enums, l->enum_count * sizeof *enums);
    enums[kind->decl].members = numbered;
    enums[kind->decl].member_count = 4;
    purr_layout from = *l;
    from.enums = enums;
    static const int32_t carried[] = {0, 0, 1, 2}; // None, one that's gone, and the two there still are
    for (int32_t i = 0; i < 4; i++) {
        const Mind mind_now = carried_mind(&from, (Mind){.kind = i, .steps = 9});
        PURR_CHECK(mind_now.kind == carried[i] && mind_now.steps == 9);
    }

    // One that named none: the number it was
    purr_layout_type *types = malloc(l->type_count * sizeof *types);
    memcpy(types, l->types, l->type_count * sizeof *types);
    purr_layout_field fields[2] = {types[mind].fields[0], types[mind].fields[1]};
    fields[0].kind = PURR_LAYOUT_INT;
    fields[0].decl = -1;
    types[mind].fields = fields;
    from = *l;
    from.types = types;
    PURR_CHECK(carried_mind(&from, (Mind){.kind = 2}).kind == 2);
    free(types);
    free(enums);
}

// A build where Unit's `position` was called `place`: the rest of Unit still
// carries over, text included.
PURR_TEST(migrate_a_game_keeps_what_has_the_same_name)
{
    const purr_layout *l = &purr_game_layout;
    purr_layout_type *types = malloc(l->type_count * sizeof *types);
    memcpy(types, l->types, l->type_count * sizeof *types);
    purr_layout old = *l;
    old.types = types;
    purr_layout_field *fields = NULL;
    for (uint32_t i = 0; i < old.type_count; i++) {
        if (strcmp(types[i].name, "Unit") != 0) continue;
        fields = malloc(types[i].field_count * sizeof *fields);
        memcpy(fields, types[i].fields, types[i].field_count * sizeof *fields);
        for (uint32_t k = 0; k < types[i].field_count; k++) {
            if (strcmp(fields[k].name, "position") == 0) fields[k].name = "place";
        }
        types[i].fields = fields;
    }
    PURR_REQUIRE(fields != NULL);

    purr_world *w = calloc(1, sizeof *w);
    purr_world *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    const purr_entity first = unit_named(w, "first");
    PURR_REQUIRE(!purr_entity_is_null(first));
    Unit before = purr_get_Unit(w, first);
    before.mode = Mode_Jump;
    purr_set_Unit(w, first, before);
    // A number none of Mode's members has, as Mode(3) makes it: there's no name to carry it by
    const purr_entity second = unit_named(w, "unit");
    PURR_REQUIRE(!purr_entity_is_null(second));
    Unit odd = purr_get_Unit(w, second);
    odd.mode = (Mode)3;
    purr_set_Unit(w, second, odd);
    purr_migration m;
    PURR_REQUIRE(carry(&old, w, copy, &m));
    const purr_entity carried = unit_named(copy, "first");
    PURR_REQUIRE(!purr_entity_is_null(carried));
    const Unit after = purr_get_Unit(copy, carried);
    PURR_CHECK(before.position.x == 1.0f && after.position.x == 0.0f); // Another name: the default
    PURR_CHECK(after.mode == Mode_Jump);
    PURR_CHECK(after.stats.level == 2);
    PURR_CHECK(purr_get_Unit(copy, unit_named(copy, "unit")).mode == Mode_Run); // ...so it's the default again
    PURR_CHECK(purr_world_entity_count(copy) == purr_world_entity_count(w));
    free(fields);
    free(types);
    purr_world_free(w);
    purr_world_free(copy);
    free(w);
    free(copy);
}

// T? fields carry over by name as what they are, a value or nothing: one with
// no value isn't given its default again, and one whose name is new is.
PURR_TEST(migrate_carries_optional_fields_as_a_value_or_nothing)
{
    const purr_layout *l = &purr_game_layout;
    purr_layout_type *types = malloc(l->type_count * sizeof *types);
    memcpy(types, l->types, l->type_count * sizeof *types);
    purr_layout old = *l;
    old.types = types;
    purr_layout_field *fields = NULL;
    for (uint32_t i = 0; i < old.type_count; i++) {
        if (strcmp(types[i].name, "Unit") != 0) continue;
        fields = malloc(types[i].field_count * sizeof *fields);
        memcpy(fields, types[i].fields, types[i].field_count * sizeof *fields);
        for (uint32_t k = 0; k < types[i].field_count; k++) {
            if (strcmp(fields[k].name, "reach") == 0) fields[k].name = "range";
        }
        types[i].fields = fields;
    }
    PURR_REQUIRE(fields != NULL);

    purr_world *w = calloc(1, sizeof *w);
    purr_world *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    const purr_entity first = unit_named(w, "first");
    const purr_entity second = unit_named(w, "unit");
    PURR_REQUIRE(!purr_entity_is_null(first) && !purr_entity_is_null(second));
    Unit one = purr_get_Unit(w, first);
    PURR_CHECK(one.rank.ok && one.rank.value == 4 && one.nick.ok && !one.reach.ok);
    one.rank = (purr_optional_int){.value = 9, .ok = true};
    one.reach = (purr_optional_float){.value = 2.5f, .ok = true};
    purr_set_Unit(w, first, one);
    Unit two = purr_get_Unit(w, second);
    two.rank = (purr_optional_int){0}; // Nothing, where the declaration's default is 4
    two.reach = (purr_optional_float){.value = 7.0f, .ok = true};
    purr_set_Unit(w, second, two);

    // To the same layout: each as it was
    purr_migration m;
    PURR_REQUIRE(carry(l, w, copy, &m));
    Unit after = purr_get_Unit(copy, unit_named(copy, "first"));
    PURR_CHECK(after.rank.ok && after.rank.value == 9 && after.reach.ok && after.reach.value == 2.5f);
    const purr_str nick = purr_text_read(&copy->heap, after.nick.value);
    PURR_CHECK(after.nick.ok && nick.bytes == 4 && memcmp(nick.ptr, "nick", 4) == 0);
    after = purr_get_Unit(copy, unit_named(copy, "unit"));
    PURR_CHECK(!after.rank.ok && after.rank.value == 0 && after.reach.ok && after.reach.value == 7.0f);
    PURR_CHECK(same(w, copy));
    purr_world_free(copy);
    memset(copy, 0, sizeof *copy);

    // From a build where `reach` had another name: it starts as its default, nothing, and the rest is as it was
    PURR_REQUIRE(carry(&old, w, copy, &m));
    after = purr_get_Unit(copy, unit_named(copy, "first"));
    PURR_CHECK(after.rank.ok && after.rank.value == 9 && after.nick.ok);
    PURR_CHECK(!after.reach.ok && after.reach.value == 0.0f);
    after = purr_get_Unit(copy, unit_named(copy, "unit"));
    PURR_CHECK(!after.rank.ok && !after.reach.ok);
    free(fields);
    free(types);
    purr_world_free(w);
    purr_world_free(copy);
    free(w);
    free(copy);
}

// The local state's bytes, carried over from layout `from` to the game's own, into `copy`.
static bool carry_local(const purr_layout *from, const purr_local *local, purr_local *copy, purr_migration *m)
{
    const purr_layout *l = &purr_game_layout;
    const uint32_t size = purr_local_pack(local, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_local_pack(local, bytes, size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    bool ok = purr_migrate_world(from, &from->local, bytes, size, l, &l->local, &carried, &carried_size, m);
    ok = ok && purr_local_unpack(copy, carried, carried_size);
    free(bytes);
    free(carried);
    return ok;
}

static bool local_text_is(const purr_local *local, const purr_text text, const char *want)
{
    const purr_str s = purr_text_read(&local->heap, text);
    return s.bytes == (int32_t)strlen(want) && memcmp(s.ptr, want, strlen(want)) == 0;
}

// The local fields of the match's components and singletons carry over with
// the local state, by name: an entity's as rows of "<Component> local", a
// singleton's as the local singleton they are.
PURR_TEST(migrate_carries_local_fields_by_name)
{
    static purr_views views;
    const purr_layout *l = &purr_game_layout;
    PURR_REQUIRE(l->local.attached_count == 1);
    PURR_REQUIRE(type_named(l, "Unit local") != NULL && type_named(l, "Score local") != NULL);
    PURR_CHECK(type_named(l, "Unit")->size == sizeof(Unit)); // The match's part, with no local fields

    purr_world *w = calloc(1, sizeof *w);
    purr_local *local = calloc(1, sizeof *local);
    purr_local *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    purr_local_init(local);
    for (int i = 0; i < 3; i++) purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    const purr_entity first = unit_named(w, "first");
    PURR_REQUIRE(purr_has_Unit_local(local, first) && local->purr_fields_Unit.rows.count == 2);
    PURR_REQUIRE(purr_get_Unit_local(local, first).drawn == 3 && local->Score_local.shown == 6);

    // To the same layout: all of them, as they were
    purr_migration m;
    PURR_REQUIRE(carry_local(l, local, copy, &m));
    Unit_local carried = purr_get_Unit_local(copy, first);
    PURR_CHECK(copy->purr_fields_Unit.rows.count == 2 && purr_has_Unit_local(copy, first));
    PURR_CHECK(carried.drawn == 3 && carried.fade == 0.125f && local_text_is(copy, carried.seen, "3 times"));
    PURR_CHECK(copy->Score_local.shown == 6);
    // ...and views go on from there
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, copy, &views);
    PURR_CHECK(purr_get_Unit_local(copy, first).drawn == 4 && copy->Score_local.shown == 8);

    // From a build where `drawn` was called `frames`: it starts at its default,
    // and the rest carries over
    purr_layout_type *types = malloc(l->type_count * sizeof *types);
    memcpy(types, l->types, l->type_count * sizeof *types);
    purr_layout old = *l;
    old.types = types;
    purr_layout_field *unit_fields = NULL;
    for (uint32_t i = 0; i < old.type_count; i++) {
        if (strcmp(types[i].name, "Unit local") != 0) continue;
        unit_fields = malloc(types[i].field_count * sizeof *unit_fields);
        memcpy(unit_fields, types[i].fields, types[i].field_count * sizeof *unit_fields);
        for (uint32_t k = 0; k < types[i].field_count; k++) {
            if (strcmp(unit_fields[k].name, "drawn") == 0) unit_fields[k].name = "frames";
        }
        types[i].fields = unit_fields;
    }
    PURR_REQUIRE(unit_fields != NULL);
    PURR_REQUIRE(carry_local(&old, local, copy, &m));
    carried = purr_get_Unit_local(copy, first);
    PURR_CHECK(purr_has_Unit_local(copy, first));
    PURR_CHECK(carried.drawn == 0); // Another name: the default
    PURR_CHECK(carried.fade == 0.125f && local_text_is(copy, carried.seen, "3 times"));
    PURR_CHECK(copy->Score_local.shown == 6);

    // From a build whose Unit had no local fields: nothing to carry, and views start them
    purr_layout none = *l;
    none.local.attached_count = 0;
    none.local.attached = NULL;
    purr_local *bare = calloc(1, sizeof *bare);
    purr_local_init(bare);
    bare->Score_local.shown = 5;
    // Its bytes, as that build packed them: with no table of local fields
    {
        const uint32_t size = purr_local_pack(bare, NULL, 0);
        uint8_t *bytes = malloc(size);
        purr_local_pack(bare, bytes, size);
        const uint32_t heap = purr_heaps_packed_size(&bare->heap);
        memmove(bytes + size - heap - 4u, bytes + size - heap, heap); // The empty table's count goes
        void *moved = NULL;
        uint32_t moved_size = 0;
        PURR_REQUIRE(purr_migrate_world(&none, &none.local, bytes, size - 4u, l, &l->local, &moved, &moved_size, &m));
        PURR_REQUIRE(purr_local_unpack(copy, moved, moved_size));
        free(bytes);
        free(moved);
    }
    PURR_CHECK(copy->purr_fields_Unit.rows.count == 0 && copy->Score_local.shown == 5);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, copy, &views);
    PURR_CHECK(purr_get_Unit_local(copy, first).drawn == 1 && local_text_is(copy, purr_get_Unit_local(copy, first).seen, "1 times"));

    // The entity it was kept for still has it, ticks later
    PURR_REQUIRE(carry_local(l, local, copy, &m));
    purr_world_tick(w);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, copy, &views);
    PURR_CHECK(purr_get_Unit_local(copy, first).drawn == 4);

    free(unit_fields);
    free(types);
    purr_world_free(w);
    purr_local_free(local);
    purr_local_free(copy);
    purr_local_free(bare);
    free(w);
    free(local);
    free(copy);
    free(bare);
}

// A game with commands keeps those waiting to be sent in its local state, and in its bytes right after its struct
// (purr_layout_world.outbox). The local state carries over with them there, and without them: they are the old
// build's wire values, which another layout has no translation of. (Every other carry of this game's local state
// here reads past an empty outbox: before the layout said there was one, none of them could.)
PURR_TEST(migrate_carries_a_local_state_whose_commands_wait_and_drops_them)
{
    static purr_views views;
    const purr_layout *l = &purr_game_layout;
    PURR_REQUIRE(l->local.outbox && !l->match.outbox);
    purr_world *w = calloc(1, sizeof *w);
    purr_local *local = calloc(1, sizeof *local);
    purr_local *copy = calloc(1, sizeof *copy);
    purr_world_init(w, 1.0f / 60.0f);
    purr_local_init(local);
    for (int i = 0; i < 3; i++) purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    PURR_REQUIRE(local->purr_outgoing_count == 0 && local->Score_local.shown == 6);
    // Two commands, sent in two frames of a machine that is in a match, with nothing taking them
    local->Session.state = PURR_SESSION_CONNECTED;
    local->Desk.award = 3;
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    local->Desk.award = 500;
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
    PURR_REQUIRE(local->purr_outgoing_count == 2 && local->Desk.award == 0 && local->Score_local.shown == 10);

    purr_migration m;
    PURR_REQUIRE(carry_local(l, local, copy, &m));
    PURR_CHECK(m.commands_dropped == 2 && m.entities_dropped == 0 && m.tasks_dropped == 0);
    PURR_CHECK(copy->purr_outgoing_count == 0);
    // ...and everything after them in the bytes is where it was: the local fields, and a view going on from them
    const purr_entity first = unit_named(w, "first");
    PURR_CHECK(copy->Score_local.shown == 10 && purr_get_Unit_local(copy, first).drawn == 5);
    PURR_CHECK(local_text_is(copy, purr_get_Unit_local(copy, first).seen, "5 times"));
    copy->Desk.award = 7;
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, copy, &views);
    PURR_CHECK(copy->purr_outgoing_count == 1 && copy->Score_local.shown == 12);

    // A count of commands that the bytes don't hold is no world of the old build
    const uint32_t size = purr_local_pack(local, NULL, 0);
    uint8_t *bytes = malloc(size);
    purr_local_pack(local, bytes, size);
    PURR_REQUIRE(bytes[l->local.size] == 2);
    bytes[l->local.size] = 0x7F;
    void *carried = NULL;
    uint32_t carried_size = 0;
    PURR_CHECK(!purr_migrate_world(l, &l->local, bytes, size, l, &l->local, &carried, &carried_size, &m));
    PURR_CHECK(carried == NULL && strstr(m.failed, "isn't a valid world of the old build") != NULL);
    free(bytes);

    purr_world_free(w);
    purr_local_free(local);
    purr_local_free(copy);
    free(w);
    free(local);
    free(copy);
}

// ---------------------------------------------------------------------------
// Checkpoints (purr/checkpoint.h): a world saved with its layout, loaded by a build of another

// A game whose worlds are their packed bytes as they are, for a checkpoint to save and load
static const old_match *checkpoint_saved;
static uint8_t *checkpoint_loaded;
static uint32_t checkpoint_loaded_size;

static uint32_t checkpoint_pack(const void *world, uint8_t *out, const uint32_t capacity)
{
    (void)world;
    if (out && capacity >= checkpoint_saved->size) memcpy(out, checkpoint_saved->bytes, checkpoint_saved->size);
    return checkpoint_saved->size;
}

static bool checkpoint_unpack(void *world, const uint8_t *data, const uint32_t size)
{
    (void)world;
    free(checkpoint_loaded);
    checkpoint_loaded = malloc(size);
    memcpy(checkpoint_loaded, data, size);
    checkpoint_loaded_size = size;
    return true;
}

static void checkpoint_free(void *world)
{
    (void)world;
}

PURR_TEST(a_checkpoint_loads_into_a_build_of_another_layout)
{
    const old_match old = make_old(0);
    checkpoint_saved = &old;
    const purr_game saving = {.world_size = 64, .hash = 1, .pack_world = checkpoint_pack, .unpack_world = checkpoint_unpack,
                              .free_world = checkpoint_free};
    purr_game loading = saving;
    loading.hash = 2; // Another layout
    const char *folder = "migrate_checkpoints";
    char why[200];
    PURR_CHECK(!purr_checkpoint_name_ok("../boss", why, sizeof why));
    PURR_CHECK(!purr_checkpoint_name_ok("", why, sizeof why));
    PURR_CHECK(purr_checkpoint_save(folder, "arena", &old_layout, &saving, old.bytes, 0, 41, why, sizeof why));
#ifndef __wasm__ // Node's WASI opens no folders on Windows; a page lists through purr run's server, not this
    char names[4][PURR_CHECKPOINT_NAME];
    PURR_CHECK(purr_checkpoint_list(folder, names, 4) == 1 && strcmp(names[0], "arena") == 0);
#endif

    // The same build: its bytes as they were
    void *world = NULL;
    int32_t player = -1;
    purr_checkpoint_loaded loaded;
    PURR_CHECK(purr_checkpoint_load(folder, "arena", &old_layout, &saving, false, &world, &player, &loaded));
    PURR_CHECK(loaded.same && loaded.tick == 41 && player == 0);
    PURR_CHECK(checkpoint_loaded_size == old.size && memcmp(checkpoint_loaded, old.bytes, old.size) == 0);
    free(world);

    // Another layout: carried over by name, as a reload carries a world
    PURR_CHECK(purr_checkpoint_load(folder, "arena", &new_layout, &loading, false, &world, &player, &loaded));
    PURR_CHECK(!loaded.same && loaded.fields_reset == 1 && loaded.carried.entities_dropped == 1); // Ball.gone; Tag only
    void *expected = NULL;
    uint32_t expected_size = 0;
    purr_migration m;
    PURR_CHECK(purr_migrate_world(&old_layout, &old_layout.match, old.bytes, old.size, &new_layout, &new_layout.match, &expected,
                                  &expected_size, &m));
    PURR_CHECK(checkpoint_loaded_size == expected_size && memcmp(checkpoint_loaded, expected, expected_size) == 0);
    free(world);

    // Alternate builds against fresh copies. Unpacking rewrites layout offsets in place. A refused scene
    // migration must leave no partial world or stale report for the next load.
    uint32_t size = 0;
    uint8_t *saved = purr_checkpoint_pack(&old_layout, &saving, old.bytes, 0, 41, &size);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    for (int i = 0; i < 128; ++i) {
        memcpy(copy, saved, size);
        PURR_CHECK(!purr_checkpoint_unpack(copy, size, "arena", &no_arena_layout, &loading, false, &world, &player, &loaded));
        PURR_CHECK(!world && player == -1 && strstr(loaded.carried.failed, "the scene Arena is gone"));
        memcpy(copy, saved, size);
        const bool same = i % 2 == 0;
        PURR_REQUIRE(purr_checkpoint_unpack(copy, size, "arena", same ? &old_layout : &new_layout, same ? &saving : &loading,
                                            false, &world, &player, &loaded));
        PURR_CHECK(loaded.same == same && loaded.tick == 41 && player == 0 && !loaded.carried.failed[0]);
        PURR_CHECK(loaded.fields_reset == (same ? 0u : 1u) && loaded.carried.entities_dropped == (same ? 0u : 1u));
        PURR_CHECK(checkpoint_loaded_size == (same ? old.size : expected_size)
                   && memcmp(checkpoint_loaded, same ? old.bytes : expected, checkpoint_loaded_size) == 0);
        free(world);
    }
    // One of the version before, which wrote a store's objects otherwise: read where the world has no store
    memcpy(copy, saved, size);
    copy[4]--;
    PURR_REQUIRE(purr_checkpoint_unpack(copy, size, "arena", &old_layout, &saving, false, &world, &player, &loaded));
    PURR_CHECK(loaded.same && checkpoint_loaded_size == old.size && memcmp(checkpoint_loaded, old.bytes, old.size) == 0);
    free(world);
    memcpy(copy, saved, size);
    copy[4]--;
    PURR_REQUIRE(purr_checkpoint_unpack(copy, size, "arena", &new_layout, &loading, false, &world, &player, &loaded));
    PURR_CHECK(!loaded.same && checkpoint_loaded_size == expected_size && memcmp(checkpoint_loaded, expected, expected_size) == 0);
    free(world);
    memcpy(copy, saved, size);
    copy[4]++; // One that comes after
    PURR_CHECK(!purr_checkpoint_unpack(copy, size, "arena", &old_layout, &saving, false, &world, &player, &loaded));
    PURR_CHECK(!world && strcmp(loaded.carried.failed, "arena was saved by another version of purr") == 0);
    free(copy);
    const purr_layout_place store = {0, PURR_LAYOUT_STORE, false};
    purr_layout stored = old_layout;
    stored.match.attached_count = 1;
    stored.match.attached = &store;
    for (int before = 0; before < 2; before++) {
        uint32_t stored_size = 0;
        uint8_t *const with_store = purr_checkpoint_pack(&stored, &saving, old.bytes, 0, 41, &stored_size);
        PURR_REQUIRE(with_store != NULL);
        with_store[4] -= (uint8_t)before;
        PURR_CHECK(purr_checkpoint_unpack(with_store, stored_size, "arena", &stored, &saving, false, &world, &player, &loaded) == !before);
        PURR_CHECK(strcmp(loaded.carried.failed, before ? "arena was saved by another version of purr" : "") == 0);
        free(world);
        free(with_store);
    }
    free(saved);
    free(expected);

    // One whose scene is gone: refused, or forced, the rest
    PURR_CHECK(!purr_checkpoint_load(folder, "arena", &no_arena_layout, &loading, false, &world, &player, &loaded));
    PURR_CHECK(strstr(loaded.carried.failed, "the scene Arena is gone") != NULL && world == NULL);
    PURR_CHECK(purr_checkpoint_load(folder, "arena", &no_arena_layout, &loading, true, &world, &player, &loaded));
    PURR_CHECK(strcmp(loaded.carried.scene_dropped, "Arena") == 0 && loaded.carried.entities_dropped == 4);
    free(world);

    // Not there, or not one
    PURR_CHECK(!purr_checkpoint_load(folder, "nowhere", &old_layout, &saving, false, &world, &player, &loaded));
    PURR_CHECK(strstr(loaded.carried.failed, "there's no checkpoint nowhere") != NULL);
    FILE *f = fopen("migrate_checkpoints/broken.checkpoint", "wb");
    fputs("not a checkpoint", f);
    fclose(f);
    PURR_CHECK(!purr_checkpoint_load(folder, "broken", &old_layout, &saving, false, &world, &player, &loaded));
    PURR_CHECK(strstr(loaded.carried.failed, "isn't a checkpoint") != NULL);

    remove("migrate_checkpoints/arena.checkpoint");
    remove("migrate_checkpoints/broken.checkpoint");
    free(checkpoint_loaded);
    checkpoint_loaded = NULL;
    free(old.bytes);
}
