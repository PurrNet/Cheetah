#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "drives.h"
#include "purr_test.h"

void b3t_check(bool enabled, bool whenever);
void b3t_forget(void);

static purr_entity at(purr_list list, int index)
{
    return *(const purr_entity *)purr_list_at(list, index, sizeof(purr_entity));
}

static Box3D_Body body(purr_world *w, int rig) { return purr_get_Box3D_Body(w, at(w->Rigs.bodies, rig)); }

// How far a hinge's or a ball's body is turned about z
static float turned(const Box3D_Body b) { return 2 * atan2f(b.rotation.value.z, b.rotation.value.w); }

static bool near(float a, float b, float by)
{
    if (fabsf(a - b) <= by) return true;
    printf("    %.4f is not %.4f\n", (double)a, (double)b);
    return false;
}

static void start(purr_world *w, int ticks)
{
    b3t_check(true, true);
    purr_world_init(w, 1.0f / 60.0f);
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
}

PURR_TEST(box3d_drives_pull_as_their_numbers_say)
{
    purr_world w = {0};
    start(&w, 61); // A second: the first tick spawns, and its step is the first
    const float reached = 3 * (1 - expf(-2 * 61 / 60.0f));
    PURR_CHECK(near(body(&w, 0).velocity.x, reached, 0.02f));
    PURR_CHECK(near(body(&w, 3).velocity.x, 2.5f * 61 / 60, 0.02f));
    PURR_CHECK(near(body(&w, 4).velocity.x, 2.5f * 61 / 60, 0.02f));
    PURR_CHECK(near(body(&w, 5).angularVelocity.z, reached, 0.02f));
    PURR_CHECK(near(body(&w, 9).angularVelocity.z, reached, 0.02f));
    PURR_CHECK(near(body(&w, 11).velocity.x, reached, 0.02f));
    for (int i = 0; i < 120; i++) purr_world_tick(&w);
    PURR_CHECK(near(body(&w, 1).position.y, -0.1f, 0.002f) && near(body(&w, 2).position.y, -0.1f, 0.002f));
    PURR_CHECK(near(turned(body(&w, 6)), 1, 0.002f));
    PURR_CHECK(near(remainderf(turned(body(&w, 7)) + 3, 6.2831853f), 0, 0.002f));
    const purr_quaternion ball = body(&w, 8).rotation;
    PURR_CHECK(near(fabsf(ball.value.x + ball.value.y + ball.value.z + ball.value.w), 2, 0.001f));
    // Its swing is held level as it spins
    const purr_quaternion spun = body(&w, 9).rotation;
    PURR_CHECK(near(spun.value.x, 0, 0.002f) && near(spun.value.y, 0, 0.002f) && near(body(&w, 9).angularVelocity.z, 3, 0.02f));
    PURR_CHECK(near(body(&w, 10).angularVelocity.z, 0, 0.01f) && near(turned(body(&w, 10)), 0, 0.01f));
    PURR_CHECK(near(body(&w, 13).angularVelocity.y, -3, 0.02f) && near(body(&w, 13).angularVelocity.z, 0, 0.01f));
    PURR_CHECK(near(body(&w, 12).position.x, 120.5f, 0.01f) && near(body(&w, 12).velocity.x, 0, 0.01f));
    purr_world_free(&w);
}

// Turned the shorter way, it never passes 0
PURR_TEST(box3d_a_drive_turns_the_shorter_way)
{
    purr_world w = {0};
    start(&w, 1);
    float least = 4;
    for (int i = 0; i < 60; i++) {
        purr_world_tick(&w);
        least = fminf(least, fabsf(turned(body(&w, 7))));
    }
    PURR_CHECK(least > 2.9f);
    purr_world_free(&w);
}

PURR_TEST(box3d_a_drive_changes_and_goes)
{
    purr_world w = {0};
    start(&w, 61);
    const purr_entity joint = at(w.Rigs.joints, 0);
    const int64_t handle = purr_get_Box3D_Joint(&w, joint).id;
    Box3D_JointDrive drive = purr_get_Box3D_JointDrive(&w, joint);
    drive.speed = -3;
    drive.damping = 1000;
    purr_set_Box3D_JointDrive(&w, joint, drive);
    for (int i = 0; i < 5; i++) purr_world_tick(&w);
    PURR_CHECK(near(body(&w, 0).velocity.x, -3, 0.01f));
    // With no drive it slides on
    w.Change.undrive = joint;
    for (int i = 0; i < 30; i++) purr_world_tick(&w);
    PURR_CHECK(!purr_has_Box3D_JointDrive(&w, joint) && purr_get_Box3D_Joint(&w, joint).id == handle);
    PURR_CHECK(near(body(&w, 0).velocity.x, -3, 0.01f));
    purr_world_free(&w);
}

PURR_TEST(box3d_drives_refuse_invalid_game_values)
{
    for (int kind = 0; kind < 5; kind++) {
        purr_world w = {0};
        start(&w, 2);
        const purr_entity joint = at(w.Rigs.joints, 8);
        Box3D_JointDrive drive = purr_get_Box3D_JointDrive(&w, joint);
        if (kind == 0) drive.stiffness = NAN;
        if (kind == 1) drive.damping = -1;
        if (kind == 2) drive.velocity.y = INFINITY;
        if (kind == 3) drive.twistMaxForce = -1;
        if (kind == 4) drive.speed = NAN;
        purr_set_Box3D_JointDrive(&w, joint, drive);
        purr_world_tick(&w);
        purr_world_tick(&w);
        PURR_CHECK(!purr_has_Box3D_Joint(&w, joint));
        purr_world_free(&w);
    }
}

PURR_TEST(box3d_drives_snapshot_restore_and_replay)
{
    purr_world w = {0}, restored = {0};
    start(&w, 31);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&w, bytes, size) == size);
    b3t_forget();
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    uint64_t sequence = 0;
    for (int i = 0; i < 90; i++) {
        purr_world_tick(&w);
        const uint64_t hash = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
        purr_world_tick(&restored);
        PURR_CHECK(purr_world_hash(&restored) == hash);
    }
    printf("  drive sequence: %016llx\n", (unsigned long long)sequence);
    PURR_CHECK(sequence == UINT64_C(0x6c08d3eba8e8379e));
    purr_world_free(&restored);
    purr_world_free(&w);
}
