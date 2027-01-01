// A world whose memory is copied to another address before every step (b3World_Rebase), on Box3D alone: what the package's
// own worlds have none of, which arenas_test.c can't hold. Names, a mesh and a terrain of several materials, joints that
// pass their threshold, images, and the debug drawing.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <box3d/box3d.h>
#include "purr_test.h"

#ifdef __wasm__
// The bridge's, which the solver's workers sleep by on the web. There are none here: one thread steps.
bool b3t_stage_sleep(const uint32_t *bits, uint32_t seen);
void b3t_stage_wake(const uint32_t *bits);
bool b3t_stage_sleep(const uint32_t *bits, const uint32_t seen) { return (void)bits, (void)seen, false; }
void b3t_stage_wake(const uint32_t *bits) { (void)bits; }
#endif

enum { TICKS = 120, ROOM = 1 << 23, SIZES = 24, IMAGE = 1 << 20, STRUCT = 1 << 16, NOTHING = 0xCD };

// The world's memory: blocks of powers of two from one of two places. One let go is zeros, and the next of its size
static union { double aligned[ROOM / 8]; uint8_t bytes[ROOM]; } places[2];
static struct { int at; size_t used; size_t free[SIZES]; } memory;

static int size_of(const size_t size)
{
    int k = 6;
    while (((size_t)1 << k) < size) k++;
    return k;
}

static uint8_t *start_of(const int place)
{
    const uintptr_t at = (uintptr_t)places[place].bytes;
    return places[place].bytes + ((64u - (at & 63u)) & 63u);
}

static void *take(const size_t size, const int alignment)
{
    (void)alignment;
    const int k = size_of(size);
    uint8_t *const base = start_of(memory.at);
    size_t at = memory.free[k];
    if (at) {
        memcpy(&memory.free[k], base + at, sizeof at);
        memset(base + at, 0, sizeof at);
        return base + at;
    }
    at = memory.used;
    memory.used += (size_t)1 << k;
    if (memory.used > ROOM - 64) return NULL;
    return base + at;
}

static void give(void *block, const size_t size)
{
    const int k = size_of(size);
    const size_t at = (size_t)((uint8_t *)block - start_of(memory.at));
    memset(block, 0, (size_t)1 << k);
    memcpy(block, &memory.free[k], sizeof at);
    memory.free[k] = at;
}

static void *run_now(b3TaskCallback *task, void *of, void *context, const char *name)
{
    (void)context, (void)name;
    task(of);
    return NULL;
}

static void nothing_left(void *task, void *context)
{
    (void)task, (void)context;
}

static uint64_t told;

static void tell(const void *bytes, const size_t size)
{
    const uint8_t *p = bytes;
    for (size_t i = 0; i < size; i++) told = (told ^ p[i]) * UINT64_C(0x100000001b3);
}

static void segment(const b3Pos a, const b3Pos b, const b3HexColor color, void *context)
{
    (void)context;
    tell(&a, sizeof a), tell(&b, sizeof b), tell(&color, sizeof color);
}

static void point(const b3Pos at, const float size, const b3HexColor color, void *context)
{
    (void)context;
    tell(&at, sizeof at), tell(&size, sizeof size), tell(&color, sizeof color);
}

static void bounds(const b3AABB box, const b3HexColor color, void *context)
{
    (void)context;
    tell(&box, sizeof box), tell(&color, sizeof color);
}

static void string(const b3Pos at, const char *said, const b3HexColor color, void *context)
{
    (void)context;
    tell(&at, sizeof at), tell(said, strlen(said)), tell(&color, sizeof color);
}

// How many pointers still lead to where the memory was, but for those from `skip` on: the hull map's buckets, where one
// that's empty again keeps its last hull's
static int left_behind(const void *of, const size_t size, const uint8_t *was, const void *skip, const size_t skipped)
{
    int count = 0;
    for (size_t i = 0; i + sizeof(uintptr_t) <= size; i += sizeof(uintptr_t)) {
        if ((uintptr_t)of + i - (uintptr_t)skip < skipped) continue;
        uintptr_t word;
        memcpy(&word, (const uint8_t *)of + i, sizeof word);
        count += word - (uintptr_t)was < memory.used;
    }
    return count;
}

// Where the memory was is written over, so whoever still reads it gets nothing of use
static b3WorldId go_to_other_place(const b3WorldId world, int *left)
{
    static union { double aligned[STRUCT / 8]; uint8_t bytes[STRUCT]; } own;
    b3World_StructSave(world, own.bytes);
    uint8_t *const from = start_of(memory.at);
    memory.at ^= 1;
    uint8_t *const to = start_of(memory.at);
    memcpy(to, from, memory.used);
    memset(from, NOTHING, memory.used);
    const b3WorldId moved = b3World_StructLoad(world.index1 - 1, own.bytes);
    const b3MovedRange range = {from, to, memory.used};
    b3World_Rebase(moved, &range, 1);
    b3World_StructSave(moved, own.bytes);
    // Where a number may look like an address there's no telling
    if (sizeof(void *) == 8) {
        const void *hulls;
        size_t size;
        b3World_HullMapRange(moved, 1, &hulls, &size);
        *left += left_behind(to, memory.used, from, hulls, size);
        *left += left_behind(own.bytes, (size_t)b3World_StructSize(), from, NULL, 0);
    }
    b3World_Relink(moved, run_now, nothing_left, NULL);
    return moved;
}

static bool untouched(const int place, const size_t size)
{
    const uint8_t *const at = start_of(place);
    bool whole = true;
    for (size_t i = 0; i < size; i++) whole &= at[i] == NOTHING;
    return whole;
}

static b3BodyId body(const b3WorldId world, const b3BodyType type, const b3Pos at, const char *name)
{
    b3BodyDef def = b3DefaultBodyDef();
    def.type = type;
    def.position = at;
    def.name = name;
    return b3CreateBody(world, &def);
}

// A match of TICKS steps, and what it said of each
static void play(const bool moves, uint64_t *went, const b3MeshData *mesh, const b3HeightFieldData *terrain)
{
    static const char *const names[] = {"crate", "barrel", "lamp", "stone", "wheel", "door", "a name longer than the others"};
    static uint8_t image[IMAGE];
    PURR_REQUIRE(b3World_StructSize() <= STRUCT);
    memset(places, 0, sizeof places);
    memset(&memory, 0, sizeof memory);
    memory.used = 64; // 0 is no block
    b3SetAllocator(take, give);
    b3WorldDef def = b3DefaultWorldDef();
    def.workerCount = 1;
    def.enqueueTask = run_now;
    def.finishTask = nothing_left;
    b3WorldId world = b3CreateWorld(&def);

    b3SurfaceMaterial materials[4];
    for (int i = 0; i < 4; i++) {
        materials[i] = b3DefaultSurfaceMaterial();
        materials[i].friction = 0.1f + 0.3f * (float)i;
        materials[i].restitution = 0.2f * (float)i;
    }
    b3ShapeDef shape = b3DefaultShapeDef();
    shape.materials = materials;
    shape.materialCount = 4;
    b3CreateMeshShape(body(world, b3_staticBody, (b3Pos){0, 0, 0}, "floor"), &shape, mesh, (b3Vec3){1, 1, 1});
    b3CreateHeightFieldShape(body(world, b3_staticBody, (b3Pos){-4, -3, -4}, "terrain"), &shape, terrain);
    shape = b3DefaultShapeDef();
    shape.enableContactEvents = true;

    b3BodyId last = b3_nullBodyId, block = b3_nullBodyId;
    b3ShapeId ball = b3_nullShapeId;
    int left = 0, events = 0;
    bool whole = true;
    for (int tick = 0; tick < TICKS; tick++) {
        const size_t written_over = memory.used;
        if (moves) world = go_to_other_place(world, &left);
        told = UINT64_C(0xcbf29ce484222325);
        // The one hull goes on the odd ticks, and another comes where its memory was: an image that named the first by its
        // address two moves ago would name it again
        if (tick % 6 == 1) {
            if (B3_IS_NON_NULL(block)) b3DestroyBody(block);
            const b3BoxHull box = b3MakeBoxHull(0.3f + 0.01f * (float)(tick / 6), 0.3f, 0.3f);
            block = body(world, b3_dynamicBody, (b3Pos){1.5f, 1.5f, 1}, "block");
            b3CreateHullShape(block, &shape, &box.base);
        }
        if (tick % 4 == 0 && tick < 80) {
            const int n = tick / 4;
            const b3BodyId made = body(world, b3_dynamicBody, (b3Pos){(float)(n % 5) - 2, 1.5f + 0.2f * (float)(n % 3), (float)(n % 4) - 2}, names[n % 7]);
            const b3Capsule capsule = {{0, -0.2f, 0}, {0, 0.2f, 0}, 0.2f};
            const b3Sphere sphere = {{0, 0, 0}, 0.3f};
            ball = n % 2 ? b3CreateCapsuleShape(made, &shape, &capsule) : b3CreateSphereShape(made, &shape, &sphere);
            b3Shape_SetName(ball, names[(n + 3) % 7]);
            if (B3_IS_NON_NULL(last)) {
                b3SphericalJointDef joint = b3DefaultSphericalJointDef();
                joint.base.bodyIdA = last;
                joint.base.bodyIdB = made;
                joint.base.localFrameA.p = (b3Vec3){0.5f, 0, 0};
                joint.base.localFrameB.p = (b3Vec3){-0.5f, 0, 0};
                joint.base.forceThreshold = 1;
                b3CreateSphericalJoint(world, &joint);
            }
            last = n % 4 == 3 ? b3_nullBodyId : made;
        }
        const b3JointEvents joints = b3World_GetJointEvents(world); // The step's before the move
        for (int i = 0; i < joints.count; i++) tell(&joints.jointEvents[i].jointId, sizeof(b3JointId));
        events += joints.count;
        const char *const name = b3Shape_GetName(ball);
        tell(name, strlen(name));

        b3World_Step(world, 1.0f / 60.0f, 4);
        const uint64_t digest = b3World_Digest(world);
        tell(&digest, sizeof digest);
        if (tick % 2 == 0) {
            int sizes[B3_SNAPSHOT_SECTIONS];
            int size = b3World_GetSnapshotAt(world, image, IMAGE, NULL, sizes);
            PURR_REQUIRE(size > 0 && size <= IMAGE);
            tell(image, (size_t)size);
            size = b3World_GetSnapshotGeometry(world, image, IMAGE);
            PURR_REQUIRE(size > 0 && size <= IMAGE);
            tell(image, (size_t)size);
        }
        b3DebugDraw draw = b3DefaultDebugDraw();
        draw.DrawSegmentFcn = segment;
        draw.DrawPointFcn = point;
        draw.DrawBoundsFcn = bounds;
        draw.DrawStringFcn = string;
        draw.drawJoints = draw.drawBounds = draw.drawMass = draw.drawBodyNames = draw.drawContacts = draw.drawIslands = true;
        b3World_Draw(world, &draw, UINT64_MAX);
        went[tick] = told;
        if (moves) whole &= untouched(memory.at ^ 1, written_over);
    }
    PURR_CHECK(events > 20);
    PURR_CHECK(left == 0);
    PURR_CHECK(whole);
    b3DestroyWorld(world);
    b3SetAllocator(NULL, NULL);
}

PURR_TEST(box3d_a_world_goes_on_at_another_address)
{
    static uint64_t stays[TICKS], goes[TICKS];
    b3MeshData *const mesh = b3CreateGridMesh(8, 8, 1, 4, true);
    b3HeightFieldData *const terrain = b3CreateWave(9, 9, (b3Vec3){1, 1, 1}, 0.1f, 0.1f, false);
    play(false, stays, mesh, terrain);
    play(true, goes, mesh, terrain);
    int first = 0;
    while (first < TICKS && stays[first] == goes[first]) first++;
    PURR_CHECK(first == TICKS);
    b3DestroyMesh(mesh);
    b3DestroyHeightField(terrain);
}
