#include <float.h>
#include <stdio.h>
#include <string.h>

#include "purr/net.h"
#include "purr/retarget.h"
#include "purr/sha256.h"
#include "purr/skinned_data.h"
#include "purr_test.h"

typedef struct test_node { const char *name; int32_t parent; purr_bone_transform local; } test_node;
typedef struct test_rig { test_node nodes[96]; int32_t count, role[PURR_HUMANOID_COUNT], helper, wrapper; } test_rig;

static int32_t add_node(test_rig *r, const char *name, const int32_t parent, const purr_float3 position)
{
    const int32_t index = r->count++;
    r->nodes[index] = (test_node){name, parent, {position, purr_identity_q(), {1, 1, 1}}};
    return index;
}

static int32_t add_role(test_rig *r, const int role, const char *name, const int32_t parent, const purr_float3 position)
{
    const int32_t index = add_node(r, name, parent, position);
    r->role[role] = index;
    return index;
}

static test_rig humanoid(const bool synty, const float size, const float arm_angle, const bool helper)
{
    test_rig r = {0};
    r.helper = r.wrapper = -1;
    for (int i = 0; i < PURR_HUMANOID_COUNT; i++) r.role[i] = -1;
    add_node(&r, "", -1, purr_f3(0, 0, 0));
    const int32_t hips = add_role(&r, PURR_HUMANOID_HIPS, synty ? "Hips" : "mixamorig:Hips", 0, purr_f3(0, size, 0));
    const int32_t spine = add_role(&r, PURR_HUMANOID_SPINE, "Spine_01", hips, purr_f3(0, size * 0.2f, 0));
    const int32_t chest = add_role(&r, PURR_HUMANOID_CHEST, "Spine_02", spine, purr_f3(0, size * 0.3f, 0));
    const int32_t upper = add_role(&r, PURR_HUMANOID_UPPER_CHEST, "Spine_03", chest, purr_f3(0, size * 0.1f, 0));
    const int32_t neck = add_role(&r, PURR_HUMANOID_NECK, "Neck", upper, purr_f3(0, size * 0.15f, 0));
    add_role(&r, PURR_HUMANOID_HEAD, "Head", neck, purr_f3(0, size * 0.15f, 0));
    for (int side = 0; side < 2; side++) {
        const float sign = side ? 1.0f : -1.0f;
        const int32_t clavicle = add_role(&r, PURR_HUMANOID_LEFT_SHOULDER + side,
            synty ? side ? "Clavicle_R" : "Clavicle_L" : side ? "mixamorig:RightShoulder" : "mixamorig:LeftShoulder",
            upper, purr_f3(sign * size * 0.1f, 0, 0));
        const int32_t arm = add_role(&r, PURR_HUMANOID_LEFT_UPPER_ARM + side,
            synty ? side ? "Shoulder_R" : "Shoulder_L" : side ? "mixamorig:RightArm" : "mixamorig:LeftArm",
            clavicle, purr_f3(sign * size * 0.2f, 0, 0));
        r.nodes[arm].local.rotation = purr_axisangle_q(purr_f3(0, 0, 1), -sign * arm_angle);
        int32_t elbow_parent = arm;
        if (helper && !side) {
            r.helper = add_node(&r, "upperarm_twist_l", arm, purr_f3(sign * size * 0.2f, 0, 0));
            elbow_parent = r.helper;
        }
        const int32_t elbow = add_role(&r, PURR_HUMANOID_LEFT_LOWER_ARM + side,
            synty ? side ? "Elbow_R" : "Elbow_L" : side ? "mixamorig:RightForeArm" : "mixamorig:LeftForeArm",
            elbow_parent, purr_f3(sign * size * (helper && !side ? 0.2f : 0.4f), 0, 0));
        const int32_t hand = add_role(&r, PURR_HUMANOID_LEFT_HAND + side,
            synty ? side ? "Hand_R" : "Hand_L" : side ? "mixamorig:RightHand" : "mixamorig:LeftHand",
            elbow, purr_f3(sign * size * 0.3f, 0, 0));
        const int32_t finger = add_role(&r, PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL + side * 15,
            side ? "Finger_01_1" : "Finger_01", hand, purr_f3(sign * size * 0.1f, 0, 0));
        const int32_t middle = add_role(&r, PURR_HUMANOID_LEFT_MIDDLE_INTERMEDIATE + side * 15,
            side ? "Finger_02_1" : "Finger_02", finger, purr_f3(sign * size * 0.04f, 0, 0));
        add_role(&r, PURR_HUMANOID_LEFT_MIDDLE_DISTAL + side * 15,
            side ? "Finger_03_1" : "Finger_03", middle, purr_f3(sign * size * 0.03f, 0, 0));
        add_role(&r, PURR_HUMANOID_LEFT_INDEX_PROXIMAL + side * 15,
            side ? "IndexFinger_01_1" : "IndexFinger_01", hand, purr_f3(sign * size * 0.1f, 0, size * 0.03f));
        const int32_t thigh = add_role(&r, PURR_HUMANOID_LEFT_UPPER_LEG + side,
            synty ? side ? "UpperLeg_R" : "UpperLeg_L" : side ? "mixamorig:RightUpLeg" : "mixamorig:LeftUpLeg",
            hips, purr_f3(sign * size * 0.12f, 0, 0));
        const int32_t shin = add_role(&r, PURR_HUMANOID_LEFT_LOWER_LEG + side,
            synty ? side ? "LowerLeg_R" : "LowerLeg_L" : side ? "mixamorig:RightLeg" : "mixamorig:LeftLeg",
            thigh, purr_f3(0, -size * 0.45f, 0));
        const int32_t foot = add_role(&r, PURR_HUMANOID_LEFT_FOOT + side,
            synty ? side ? "Ankle_R" : "Ankle_L" : side ? "mixamorig:RightFoot" : "mixamorig:LeftFoot",
            shin, purr_f3(0, -size * 0.45f, 0));
        add_role(&r, PURR_HUMANOID_LEFT_TOES + side, side ? "Ball_R" : "Ball_L", foot, purr_f3(0, -size * 0.05f, size * 0.1f));
    }
    add_node(&r, "ik_foot_root", 0, purr_f3(0, 0, 0));
    add_node(&r, "abac_dyn_cape", chest, purr_f3(0, 0, -size * 0.1f));
    return r;
}

static void put_word(uint8_t *p, const uint32_t at, const uint32_t value)
{
    for (uint32_t i = 0; i < 4u; i++) p[at + i] = (uint8_t)(value >> (i * 8u));
}

static void put_number(uint8_t *p, const uint32_t at, const float value) { put_word(p, at, purr_f_bits(value)); }

static purr_list model_of_nodes(const test_node *nodes, const int32_t count)
{
    size_t room = PURR_SKINNED_HEADER_SIZE + (size_t)count * PURR_SKINNED_NODE_SIZE + 3u;
    for (int32_t i = 0; i < count; i++) room += strlen(nodes[i].name) + 1u;
    uint8_t *bytes = purr_scratch_memory(room);
    memset(bytes, 0, room);
    put_word(bytes, 0, PURR_SKINNED_DATA_MAGIC);
    put_word(bytes, 4, PURR_SKINNED_DATA_VERSION);
    put_word(bytes, 16, (uint32_t)count);
    put_word(bytes, 20, PURR_SKINNED_HEADER_SIZE);
    uint32_t name_at = PURR_SKINNED_HEADER_SIZE + (uint32_t)count * PURR_SKINNED_NODE_SIZE;
    const uint32_t names = name_at;
    for (int32_t i = 0; i < count; i++) {
        const test_node n = nodes[i];
        const uint32_t at = PURR_SKINNED_HEADER_SIZE + (uint32_t)i * PURR_SKINNED_NODE_SIZE;
        const uint32_t length = (uint32_t)strlen(n.name);
        put_word(bytes, at, (uint32_t)n.parent);
        put_word(bytes, at + 4u, i ? (uint32_t)i - 1u : UINT32_MAX);
        put_word(bytes, at + 8u, name_at); put_word(bytes, at + 12u, length);
        memcpy(bytes + name_at, n.name, length + 1u); name_at += length + 1u;
        const float values[] = {n.local.position.x, n.local.position.y, n.local.position.z,
            n.local.rotation.value.x, n.local.rotation.value.y, n.local.rotation.value.z, n.local.rotation.value.w,
            n.local.scale.x, n.local.scale.y, n.local.scale.z};
        for (uint32_t k = 0; k < 10u; k++) put_number(bytes, at + 16u + k * 4u, values[k]);
    }
    put_word(bytes, 72, names); put_word(bytes, 76, name_at - names);
    const uint32_t size = (name_at + 3u) & ~3u;
    for (uint32_t at = 24; at <= 64; at += 8u) put_word(bytes, at + 4u, size);
    put_word(bytes, 80, size); put_word(bytes, 8, size);
    purr_sha256_of(bytes + PURR_SKINNED_HEADER_SIZE, size - PURR_SKINNED_HEADER_SIZE, bytes + 88);
    return purr_list_from(bytes, (int32_t)size, 1u);
}

static purr_list model_of(const test_rig *r) { return model_of_nodes(r->nodes, r->count); }

static purr_list reference_of(const test_rig *r)
{
    purr_bone_transform transforms[96];
    for (int32_t i = 0; i < r->count; i++) transforms[i] = r->nodes[i].local;
    return purr_list_from(transforms, r->count, sizeof *transforms);
}

static int32_t role_at(const purr_list bones, const int role)
{
    const int32_t *at = purr_list_at(bones, role, sizeof *at);
    return at ? *at : -1;
}

static purr_bone_transform *transform_at(const purr_list pose, const int32_t index)
{
    return purr_list_at_mut(pose, index, sizeof(purr_bone_transform));
}

static purr_float3 model_position(const purr_list data, const purr_list pose, const int32_t node)
{
    const purr_float4x4 matrix = purr_skinned_model(data, pose, node);
    return purr_f3(matrix.c3.x, matrix.c3.y, matrix.c3.z);
}

static uint64_t transform_hash(const purr_list pose)
{
    uint64_t hash = PURR_HASH_START;
    for (int32_t i = 0; i < purr_list_count(pose); i++) {
        const purr_bone_transform *value = purr_list_at(pose, i, sizeof *value);
        hash = purr_hash_more(hash, value, sizeof *value);
    }
    return purr_hash_end(hash);
}

static uint64_t byte_hash(const purr_list bytes)
{
    uint64_t hash = PURR_HASH_START;
    for (int32_t i = 0; i < purr_list_count(bytes); i++) hash = purr_hash_more(hash, purr_list_at(bytes, i, 1u), 1u);
    return purr_hash_end(hash);
}

static bool near3(const purr_float3 a, const purr_float3 b)
{
    return purr_length_f3(purr_sub_f3(a, b)) < 0.0001f;
}

typedef struct prepared { purr_list source, target, source_pose, target_pose, source_bones, source_status, target_bones, target_status, map; float scale; } prepared;

static bool prepare(const test_rig *source, const test_rig *target, prepared *p)
{
    memset(p, 0, sizeof *p);
    p->source = model_of(source); p->target = model_of(target);
    p->source_pose = reference_of(source); p->target_pose = reference_of(target);
    return purr_skinned_valid(p->source) && purr_skinned_valid(p->target)
        && purr_humanoid_auto(p->source, p->source_pose, &p->source_bones, &p->source_status, PURR_IN_SCRATCH)
        && purr_humanoid_auto(p->target, p->target_pose, &p->target_bones, &p->target_status, PURR_IN_SCRATCH)
        && purr_retarget_create(p->source, p->source, p->source_pose, p->source_bones, p->source_status,
            p->target, p->target_pose, p->target_bones, p->target_status, &p->map, &p->scale, PURR_IN_SCRATCH) == PURR_RETARGET_OK;
}

static bool apply(const prepared *p, const purr_list input, purr_list *out)
{
    return purr_retarget_apply(p->map, p->source, input, p->target, p->scale, purr_f3(0, 0, 0), 0, 1, 1, out, PURR_IN_SCRATCH);
}

PURR_TEST(retarget_auto_matches_mixamo_synty_chains_and_finger_suffixes)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0.5f, true);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    PURR_CHECK(purr_abs_f(p.scale - 2.0f) < 0.00001f);
    for (int role = 0; role < PURR_HUMANOID_COUNT; role++) {
        PURR_CHECK(role_at(p.source_bones, role) == source.role[role]);
        PURR_CHECK(role_at(p.target_bones, role) == target.role[role]);
        if (source.role[role] >= 0) PURR_CHECK(role_at(p.source_status, role) == PURR_HUMANOID_AUTOMATIC);
        if (target.role[role] >= 0) PURR_CHECK(role_at(p.target_status, role) == PURR_HUMANOID_AUTOMATIC);
    }
    // Crossing the hands in a deliberately edited reference cannot make the
    // geometry fallback steal fingers from their known anatomical parent.
    purr_list crossed = purr_list_copy(p.target_pose, sizeof(purr_bone_transform));
    transform_at(crossed, target.role[PURR_HUMANOID_LEFT_HAND])->position.x = 10.0f;
    purr_list roles = {0}, statuses = {0};
    PURR_REQUIRE(purr_humanoid_auto(p.target, crossed, &roles, &statuses, PURR_IN_SCRATCH));
    PURR_CHECK(role_at(roles, PURR_HUMANOID_LEFT_MIDDLE_INTERMEDIATE) == target.role[PURR_HUMANOID_LEFT_MIDDLE_INTERMEDIATE]);
    PURR_CHECK(role_at(roles, PURR_HUMANOID_RIGHT_MIDDLE_INTERMEDIATE) == target.role[PURR_HUMANOID_RIGHT_MIDDLE_INTERMEDIATE]);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_calibrates_a_pose_and_bone_axes_preserving_target_lengths)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false);
    test_rig target = humanoid(true, 2, PURR_PI_F / 6.0f, false);
    const int32_t arm = target.role[PURR_HUMANOID_LEFT_UPPER_ARM];
    const int32_t elbow = target.role[PURR_HUMANOID_LEFT_LOWER_ARM];
    const purr_quaternion roll = purr_axisangle_q(purr_f3(1, 0, 0), 0.7f);
    target.nodes[arm].local.rotation = purr_mul_q(target.nodes[arm].local.rotation, roll);
    target.nodes[elbow].local.rotation = purr_conjugate_q(roll);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list output = {0};
    PURR_REQUIRE(apply(&p, p.source_pose, &output));
    const purr_float3 shoulder = model_position(p.target, output, arm);
    const purr_float3 rest_elbow = model_position(p.target, output, elbow);
    PURR_CHECK(near3(purr_sub_f3(rest_elbow, shoulder), purr_f3(-0.8f, 0, 0)));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform));
    transform_at(animated, source.role[PURR_HUMANOID_LEFT_UPPER_ARM])->rotation = purr_axisangle_q(purr_f3(0, 0, 1), -PURR_PI_F * 0.5f);
    PURR_REQUIRE(apply(&p, animated, &output));
    PURR_CHECK(near3(purr_sub_f3(model_position(p.target, output, elbow), shoulder), purr_f3(0, 0.8f, 0)));
    for (int32_t i = 0; i < target.count; i++) if (i != target.role[PURR_HUMANOID_HIPS]) {
        const purr_bone_transform *local = purr_list_at(output, i, sizeof *local);
        PURR_CHECK(near3(local->position, target.nodes[i].local.position));
        PURR_CHECK(near3(local->scale, target.nodes[i].local.scale));
    }
    // Axial rotation survives different rest rolls, independently of swing.
    transform_at(animated, source.role[PURR_HUMANOID_LEFT_UPPER_ARM])->rotation = purr_axisangle_q(purr_f3(1, 0, 0), 0.4f);
    PURR_REQUIRE(apply(&p, animated, &output));
    const purr_float4x4 matrix = purr_skinned_model(p.target, output, arm);
    const purr_float3 expected_up = purr_rotate_q(purr_mul_q(purr_axisangle_q(purr_f3(1, 0, 0), 0.4f), roll), purr_f3(0, 1, 0));
    PURR_CHECK(near3(purr_f3(matrix.c1.x, matrix.c1.y, matrix.c1.z), expected_up));
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_twist_helpers_do_not_distribute_elbow_swing)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 1, 0, true);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), output = {0};
    transform_at(animated, source.role[PURR_HUMANOID_LEFT_LOWER_ARM])->rotation = purr_axisangle_q(purr_f3(0, 0, 1), PURR_PI_F * 0.5f);
    PURR_REQUIRE(apply(&p, animated, &output));
    const purr_float3 elbow = model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_LOWER_ARM]);
    PURR_CHECK(near3(elbow, model_position(p.source, animated, source.role[PURR_HUMANOID_LEFT_LOWER_ARM])));
    PURR_CHECK(near3(model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_HAND]), model_position(p.source, animated, source.role[PURR_HUMANOID_LEFT_HAND])));
    const purr_bone_transform *helper = purr_list_at(output, target.helper, sizeof *helper);
    PURR_CHECK(purr_abs_f(purr_dot_q(helper->rotation, purr_identity_q())) > 0.99999f);
    transform_at(animated, source.role[PURR_HUMANOID_LEFT_LOWER_ARM])->rotation = purr_axisangle_q(purr_f3(1, 0, 0), PURR_PI_F * 0.5f);
    PURR_REQUIRE(apply(&p, animated, &output));
    helper = purr_list_at(output, target.helper, sizeof *helper);
    PURR_CHECK(near3(purr_rotate_q(helper->rotation, purr_f3(0, 1, 0)), purr_f3(0, purr_sqrt_f(0.5f), purr_sqrt_f(0.5f))));
    PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 0, &output, PURR_IN_SCRATCH));
    helper = purr_list_at(output, target.helper, sizeof *helper);
    PURR_CHECK(purr_abs_f(purr_dot_q(helper->rotation, purr_identity_q())) > 0.99999f);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_root_controls_and_unrelated_target_bones)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), output = {0};
    transform_at(animated, source.role[PURR_HUMANOID_HIPS])->position.x += 1.0f;
    PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(3, 4, 5), 90, 1, 1, &output, PURR_IN_SCRATCH));
    PURR_CHECK(near3(model_position(p.target, output, target.role[PURR_HUMANOID_HIPS]), purr_f3(3, 6, 3)));
    const purr_bone_transform *cape = purr_list_at(output, target.count - 1, sizeof *cape);
    PURR_CHECK(memcmp(cape, &target.nodes[target.count - 1].local, sizeof *cape) == 0);
    PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, 0, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_SCRATCH));
    PURR_CHECK(near3(model_position(p.target, output, target.role[PURR_HUMANOID_HIPS]), purr_f3(0, 2, 0)));
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_reference_body_facing_calibrates_rotation_and_travel)
{
    const uint64_t mark = purr_scratch_mark();
    test_rig source = humanoid(false, 1, 0, false);
    const test_rig target = humanoid(true, 2, 0, false);
    source.nodes[0].local.rotation = purr_axisangle_q(purr_f3(0, 1, 0), PURR_PI_F * 0.5f);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), output = {0};
    transform_at(animated, source.role[PURR_HUMANOID_HIPS])->position.x += 1.0f;
    transform_at(animated, source.role[PURR_HUMANOID_LEFT_UPPER_ARM])->rotation = purr_axisangle_q(purr_f3(0, 0, 1), -PURR_PI_F * 0.5f);
    PURR_REQUIRE(apply(&p, animated, &output));
    PURR_CHECK(near3(model_position(p.target, output, target.role[PURR_HUMANOID_HIPS]), purr_f3(2, 2, 0)));
    const purr_float3 shoulder = model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_UPPER_ARM]);
    const purr_float3 elbow = model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_LOWER_ARM]);
    PURR_CHECK(near3(purr_sub_f3(elbow, shoulder), purr_f3(0, 0.8f, 0)));
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_different_spine_counts_distribute_between_semantic_anchors)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false);
    test_rig target = humanoid(true, 1, 0, false);
    const int32_t inserted = target.role[PURR_HUMANOID_CHEST];
    for (int32_t i = target.count; i > inserted; i--) target.nodes[i] = target.nodes[i - 1];
    target.count++;
    for (int32_t i = 0; i < target.count; i++) if (target.nodes[i].parent >= inserted) target.nodes[i].parent++;
    for (int role = 0; role < PURR_HUMANOID_COUNT; role++) if (target.role[role] >= inserted) target.role[role]++;
    target.nodes[inserted].name = "torso_helper";
    target.nodes[inserted].local.position.y = 0.15f;
    target.nodes[inserted + 1].parent = inserted;
    target.nodes[inserted + 1].local.position.y = 0.15f;
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), output = {0};
    transform_at(animated, source.role[PURR_HUMANOID_CHEST])->rotation = purr_axisangle_q(purr_f3(0, 0, 1), PURR_PI_F * 0.5f);
    PURR_REQUIRE(apply(&p, animated, &output));
    const purr_float4x4 helper = purr_skinned_model(p.target, output, inserted);
    PURR_CHECK(near3(purr_f3(helper.c0.x, helper.c0.y, helper.c0.z), purr_f3(purr_sqrt_f(0.5f), purr_sqrt_f(0.5f), 0)));
    const purr_float4x4 chest = purr_skinned_model(p.target, output, target.role[PURR_HUMANOID_CHEST]);
    PURR_CHECK(near3(purr_f3(chest.c0.x, chest.c0.y, chest.c0.z), purr_f3(0, 1, 0)));
    PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(0, 0, 0), 0, 0, 1, &output, PURR_IN_SCRATCH));
    const purr_bone_transform *local = purr_list_at(output, inserted, sizeof *local);
    PURR_CHECK(near3(purr_rotate_q(local->rotation, purr_f3(1, 0, 0)), purr_f3(1, 0, 0)));
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_auto_ignores_mesh_aliases_and_handles_toe_and_mitten_chains)
{
    const uint64_t mark = purr_scratch_mark();
    test_rig source = humanoid(true, 1, 0, false);
    const int32_t geometry = add_node(&source, "GEO", 0, purr_f3(0, 0, 0));
    add_node(&source, "mannequin_geo_pelvis", geometry, purr_f3(0, 0, 0));
    add_node(&source, "mannequin_geo_lowerarm_l", geometry, purr_f3(0, 0, 0));
    add_node(&source, "character_mesh_head", geometry, purr_f3(0, 0, 0));
    add_node(&source, "Toes_L", source.role[PURR_HUMANOID_LEFT_TOES], purr_f3(0, 0, 0.05f));
    source.nodes[source.role[PURR_HUMANOID_LEFT_INDEX_PROXIMAL]].name = "FingerIndex_01_L";
    purr_list roles = {0}, statuses = {0};
    PURR_REQUIRE(purr_humanoid_auto(model_of(&source), reference_of(&source), &roles, &statuses, PURR_IN_SCRATCH));
    for (int role = 0; role < PURR_HUMANOID_COUNT; role++) if (source.role[role] >= 0) {
        PURR_CHECK(role_at(roles, role) == source.role[role]);
        PURR_CHECK(role_at(statuses, role) == PURR_HUMANOID_AUTOMATIC);
    }
    source.nodes[source.role[PURR_HUMANOID_LEFT_MIDDLE_INTERMEDIATE]].parent = source.role[PURR_HUMANOID_LEFT_HAND];
    PURR_REQUIRE(purr_humanoid_auto(model_of(&source), reference_of(&source), &roles, &statuses, PURR_IN_SCRATCH));
    PURR_CHECK(role_at(statuses, PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL) == PURR_HUMANOID_UNCERTAIN);
    PURR_CHECK(role_at(roles, PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL) == -1);
    PURR_CHECK(role_at(roles, PURR_HUMANOID_LEFT_INDEX_PROXIMAL) == source.role[PURR_HUMANOID_LEFT_INDEX_PROXIMAL]);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_optional_reference_fingers_may_be_absent_from_actual_export)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0.4f, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    test_rig body = source;
    for (int role = PURR_HUMANOID_LEFT_THUMB_PROXIMAL; role < PURR_HUMANOID_UPPER_CHEST; role++)
        if (body.role[role] >= 0) body.nodes[body.role[role]].name = "";
    const purr_list body_data = model_of(&body), body_pose = reference_of(&body);
    purr_list map = {0}, output = {0};
    float scale;
    PURR_REQUIRE(purr_retarget_create(body_data, p.source, p.source_pose, p.source_bones, p.source_status,
        p.target, p.target_pose, p.target_bones, p.target_status, &map, &scale, PURR_IN_SCRATCH) == PURR_RETARGET_OK);
    PURR_REQUIRE(purr_retarget_apply(map, body_data, body_pose, p.target, scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_SCRATCH));
    PURR_CHECK(role_at(p.source_bones, PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL) == source.role[PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL]);
    PURR_CHECK(near3(model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_HAND]), purr_f3(-2, 3.2f, 0)));
    const purr_float3 hand = model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_HAND]);
    const purr_float3 finger = model_position(p.target, output, target.role[PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL]);
    PURR_CHECK(near3(purr_sub_f3(finger, hand), purr_f3(-0.2f, 0, 0)));
    purr_scratch_reset(mark);
}

// A different exporter reorders independent branches, adds a centimetre
// armature object, and stores a take's first frame as its node defaults.
static test_rig animation_export(const test_rig *reference, const bool changed_defaults)
{
    test_rig out = {0};
    out.helper = -1;
    int32_t mapping[96];
    for (int i = 0; i < 96; i++) mapping[i] = -1;
    for (int i = 0; i < PURR_HUMANOID_COUNT; i++) out.role[i] = -1;
    mapping[0] = add_node(&out, "", -1, purr_f3(0, 0, 0));
    out.wrapper = add_node(&out, "Armature", 0, purr_f3(0, 0, 0));
    out.nodes[out.wrapper].local.scale = purr_f3_splat(0.01f);
    for (int32_t pass = 0; pass < reference->count; pass++) {
        for (int32_t n = reference->count - 1; n > 0; n--) {
            if (mapping[n] >= 0 || mapping[reference->nodes[n].parent] < 0) continue;
            const test_node original = reference->nodes[n];
            const int32_t parent = original.parent == 0 ? out.wrapper : mapping[original.parent];
            const int32_t made = add_node(&out, original.name, parent, purr_mul_f3(original.local.position, purr_f3_splat(100.0f)));
            out.nodes[made].local.rotation = original.local.rotation;
            mapping[n] = made;
        }
    }
    for (int role = 0; role < PURR_HUMANOID_COUNT; role++) if (reference->role[role] >= 0) out.role[role] = mapping[reference->role[role]];
    if (changed_defaults) {
        out.nodes[out.role[PURR_HUMANOID_LEFT_UPPER_ARM]].local.rotation = purr_axisangle_q(purr_f3(0, 1, 0), 0.9f);
        out.nodes[out.role[PURR_HUMANOID_HIPS]].local.position.z += 55.0f;
    }
    return out;
}

PURR_TEST(retarget_reference_is_independent_of_animation_defaults_order_and_wrappers)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0.4f, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    const test_rig export_defaults = animation_export(&source, true), export_reference = animation_export(&source, false);
    const purr_list animation_data = model_of(&export_defaults);
    purr_list animation_pose = reference_of(&export_reference), map = {0}, expected = {0}, output = {0};
    float ratio = 0.0f;
    PURR_REQUIRE(purr_retarget_create(animation_data, p.source, p.source_pose, p.source_bones, p.source_status,
        p.target, p.target_pose, p.target_bones, p.target_status, &map, &ratio, PURR_IN_SCRATCH) == PURR_RETARGET_OK);
    PURR_CHECK(purr_abs_f(ratio - 2.0f) < 0.0001f);
    PURR_REQUIRE(apply(&p, p.source_pose, &expected));
    PURR_REQUIRE(purr_retarget_apply(map, animation_data, animation_pose, p.target, ratio, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_SCRATCH));
    for (int32_t i = 0; i < target.count; i++) PURR_CHECK(near3(model_position(p.target, output, i), model_position(p.target, expected, i)));
    transform_at(animation_pose, export_reference.role[PURR_HUMANOID_HIPS])->position.x += 100.0f;
    PURR_REQUIRE(purr_retarget_apply(map, animation_data, animation_pose, p.target, ratio, purr_f3(0, 0, 0), 0, 1, 1, &animation_pose, PURR_IN_SCRATCH));
    PURR_CHECK(purr_list_count(animation_pose) == target.count);
    PURR_CHECK(near3(model_position(p.target, animation_pose, target.role[PURR_HUMANOID_HIPS]), purr_f3(2, 2, 0)));
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_missing_ambiguous_manual_and_invalid_references_are_atomic)
{
    const uint64_t mark = purr_scratch_mark();
    test_rig source = humanoid(false, 1, 0, false);
    const test_rig target = humanoid(true, 1, 0, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    const uint64_t original = byte_hash(p.map);
    const float before_scale = p.scale;
    source.nodes[source.role[PURR_HUMANOID_LEFT_HAND]].name = "custom_wrist";
    const purr_list missing_data = model_of(&source), missing_pose = reference_of(&source);
    purr_list roles = {0}, statuses = {0};
    PURR_REQUIRE(purr_humanoid_auto(missing_data, missing_pose, &roles, &statuses, PURR_IN_SCRATCH));
    // A non-anatomical name still contains wrist, so use a truly opaque name.
    source.nodes[source.role[PURR_HUMANOID_LEFT_HAND]].name = "custom_joint";
    const purr_list opaque = model_of(&source);
    PURR_REQUIRE(purr_humanoid_auto(opaque, missing_pose, &roles, &statuses, PURR_IN_SCRATCH));
    PURR_CHECK(purr_retarget_create(opaque, opaque, missing_pose, roles, statuses, p.target, p.target_pose,
        p.target_bones, p.target_status, &p.map, &p.scale, PURR_IN_SCRATCH) == PURR_RETARGET_MISSING_BONE);
    PURR_CHECK(byte_hash(p.map) == original && p.scale == before_scale);
    *(int32_t *)purr_list_at_mut(roles, PURR_HUMANOID_LEFT_HAND, sizeof(int32_t)) = source.role[PURR_HUMANOID_LEFT_HAND];
    *(int32_t *)purr_list_at_mut(statuses, PURR_HUMANOID_LEFT_HAND, sizeof(int32_t)) = PURR_HUMANOID_MANUAL;
    PURR_REQUIRE(purr_retarget_create(opaque, opaque, missing_pose, roles, statuses, p.target, p.target_pose,
        p.target_bones, p.target_status, &p.map, &p.scale, PURR_IN_SCRATCH) == PURR_RETARGET_OK);
    source.nodes[source.role[PURR_HUMANOID_LEFT_HAND]].name = "mixamorig:LeftHand";
    add_node(&source, "mixamorig:LeftHand", 0, purr_f3(3, 2, 1));
    const purr_list duplicate = model_of(&source), duplicate_pose = reference_of(&source);
    PURR_REQUIRE(purr_humanoid_auto(duplicate, duplicate_pose, &roles, &statuses, PURR_IN_SCRATCH));
    PURR_CHECK(role_at(statuses, PURR_HUMANOID_LEFT_HAND) == PURR_HUMANOID_UNCERTAIN);
    PURR_CHECK(purr_retarget_create(duplicate, duplicate, duplicate_pose, roles, statuses, p.target, p.target_pose,
        p.target_bones, p.target_status, &p.map, &p.scale, PURR_IN_SCRATCH) == PURR_RETARGET_AMBIGUOUS_BONE);
    purr_list invalid = purr_list_copy(p.target_pose, sizeof(purr_bone_transform));
    transform_at(invalid, target.role[PURR_HUMANOID_LEFT_HAND])->scale.y = 2.0f;
    PURR_CHECK(purr_retarget_create(p.source, p.source, p.source_pose, p.source_bones, p.source_status,
        p.target, invalid, p.target_bones, p.target_status, &p.map, &p.scale, PURR_IN_SCRATCH) == PURR_RETARGET_UNSUPPORTED_SCALE);
    transform_at(invalid, target.role[PURR_HUMANOID_LEFT_HAND])->scale.y = 1.0f;
    transform_at(invalid, target.role[PURR_HUMANOID_LEFT_HAND])->position.x = purr_f_from_bits(0x7fc00000u);
    PURR_CHECK(purr_retarget_create(p.source, p.source, p.source_pose, p.source_bones, p.source_status,
        p.target, invalid, p.target_bones, p.target_status, &p.map, &p.scale, PURR_IN_SCRATCH) == PURR_RETARGET_INVALID_REFERENCE_POSE);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_invalid_input_leaves_pose_and_heap_unchanged)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0.4f, true);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_heaps heap = {0}, snapshot = {0};
    purr_text_use(&heap, NULL);
    purr_list output = {0}, kept_map = {0};
    purr_list_set(&output, p.target_pose, sizeof(purr_bone_transform), PURR_IN_MATCH);
    purr_list_set(&kept_map, p.map, 1u, PURR_IN_MATCH);
    purr_heaps_copy(&snapshot, &heap);
    const uint64_t before_pose = transform_hash(output), before_heap = purr_heaps_hash(PURR_HASH_START, &heap);
    purr_list bad = purr_list_copy(p.source_pose, sizeof(purr_bone_transform));
    transform_at(bad, source.role[PURR_HUMANOID_LEFT_UPPER_ARM])->rotation.value.x = purr_f_from_bits(0x7f800000u);
    PURR_CHECK(!purr_retarget_apply(kept_map, p.source, bad, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
    PURR_CHECK(transform_hash(output) == before_pose && purr_heaps_hash(PURR_HASH_START, &heap) == before_heap);
    const float values[] = {-1.0f, purr_f_from_bits(0x7f800000u), purr_f_from_bits(0x7fc00000u)};
    for (uint32_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        PURR_CHECK(!purr_retarget_apply(kept_map, p.source, p.source_pose, p.target, values[i], purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
        PURR_CHECK(transform_hash(output) == before_pose && purr_heaps_hash(PURR_HASH_START, &heap) == before_heap);
    }
    PURR_CHECK(!purr_retarget_apply(kept_map, p.target, p.source_pose, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
    PURR_CHECK(!purr_retarget_apply((purr_list){purr_handle_of(PURR_IN_SCRATCH, PURR_HANDLE_OFFSET - 3u)}, p.source, p.source_pose, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
    const int32_t length = purr_list_count(p.map);
    const void *bytes = purr_list_at(p.map, 0, 1u);
    for (int32_t cut = 0; cut < length; cut++) {
        const uint64_t cut_mark = purr_scratch_mark();
        const purr_list truncated = purr_list_from(bytes, cut, 1u);
        PURR_CHECK(!purr_retarget_apply(truncated, p.source, p.source_pose, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
        purr_scratch_reset(cut_mark);
    }
    PURR_CHECK(transform_hash(output) == before_pose && purr_heaps_hash(PURR_HASH_START, &heap) == before_heap);
    PURR_REQUIRE(purr_retarget_apply(kept_map, p.source, p.source_pose, p.target, p.scale, purr_f3(1, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
    const purr_bone_transform *old = purr_list_read(&snapshot, output, target.role[PURR_HUMANOID_HIPS], sizeof *old);
    PURR_REQUIRE(old);
    PURR_CHECK(old->position.x == 0.0f);
    const uint64_t settled = purr_heaps_hash(PURR_HASH_START, &heap);
    for (int i = 0; i < 20; i++) PURR_CHECK(purr_retarget_apply(kept_map, p.source, p.source_pose, p.target, p.scale, purr_f3(1, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
    PURR_CHECK(purr_heaps_hash(PURR_HASH_START, &heap) == settled);
    purr_heaps_free(&snapshot); purr_heaps_free(&heap); purr_text_use(NULL, NULL);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_crossplatform_pose_bits)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 1.7f, 0.43f, true);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), output = {0};
    uint64_t hash = PURR_HASH_START;
    for (int frame = 0; frame < 13; frame++) {
        const float t = (float)frame * 0.13f;
        transform_at(animated, source.role[PURR_HUMANOID_HIPS])->position = purr_f3(t, 1.0f + t * 0.07f, -t * 0.2f);
        transform_at(animated, source.role[PURR_HUMANOID_LEFT_UPPER_ARM])->rotation = purr_euler_q(purr_f3(t * 0.17f, t * 0.23f, -t));
        transform_at(animated, source.role[PURR_HUMANOID_LEFT_LOWER_ARM])->rotation = purr_euler_q(purr_f3(t, 0, t * 0.11f));
        transform_at(animated, source.role[PURR_HUMANOID_SPINE])->rotation = purr_euler_q(purr_f3(t * 0.09f, -t * 0.31f, t * 0.05f));
        PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(0.1f, -0.04f, 0.2f), 17.0f, 0.7f, 0.8f, &output, PURR_IN_SCRATCH));
        const uint64_t value = transform_hash(output);
        hash = purr_hash_more(hash, &value, sizeof value);
    }
    hash = purr_hash_end(hash);
    PURR_CHECK(hash == UINT64_C(0x1c354e8036dca9f4));
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_reuses_scratch_output_without_retaining_staging)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0.4f, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list output = {0};
    PURR_REQUIRE(apply(&p, p.source_pose, &output));
    const uint64_t expected = transform_hash(output);
    const uint64_t settled = purr_scratch_mark();
    for (int i = 0; i < 40; i++) {
        PURR_REQUIRE(apply(&p, p.source_pose, &output));
        PURR_CHECK(purr_scratch_mark() == settled);
        PURR_CHECK(transform_hash(output) == expected);
    }
    purr_list alias = purr_list_copy(p.source_pose, sizeof(purr_bone_transform));
    const uint64_t alias_mark = purr_scratch_mark();
    PURR_REQUIRE(apply(&p, alias, &alias));
    PURR_CHECK(purr_scratch_mark() == alias_mark);
    PURR_CHECK(transform_hash(alias) == expected);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_chunked_lists_keep_pose_bits_and_copy_on_write)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0.4f, true);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    // More transforms than one heap chunk exercises both read-view chunk
    // transitions and every committed output run, not just its first page.
    const int32_t source_count = (int32_t)(PURR_LIST_CHUNK / sizeof(purr_bone_transform)) + 19;
    const int32_t target_count = source_count + 13;
    test_node *source_nodes = purr_scratch_memory((size_t)source_count * sizeof *source_nodes);
    test_node *target_nodes = purr_scratch_memory((size_t)target_count * sizeof *target_nodes);
    memcpy(source_nodes, source.nodes, (size_t)source.count * sizeof *source_nodes);
    memcpy(target_nodes, target.nodes, (size_t)target.count * sizeof *target_nodes);
    for (int32_t i = source.count; i < source_count; i++)
        source_nodes[i] = (test_node){"unused_helper", 0, {purr_f3((float)i * 0.01f, 0, 0), purr_identity_q(), {1, 1, 1}}};
    for (int32_t i = target.count; i < target_count; i++)
        target_nodes[i] = (test_node){"unused_helper", 0, {purr_f3((float)i * 0.02f, 0, 0), purr_identity_q(), {1, 1, 1}}};
    p.source = model_of_nodes(source_nodes, source_count);
    p.target = model_of_nodes(target_nodes, target_count);
    purr_list_resize(&p.source_pose, source_count, sizeof(purr_bone_transform), PURR_IN_SCRATCH);
    purr_list_resize(&p.target_pose, target_count, sizeof(purr_bone_transform), PURR_IN_SCRATCH);
    for (int32_t i = source.count; i < source_count; i++) *transform_at(p.source_pose, i) = source_nodes[i].local;
    for (int32_t i = target.count; i < target_count; i++) *transform_at(p.target_pose, i) = target_nodes[i].local;
    PURR_REQUIRE(purr_retarget_create(p.source, p.source, p.source_pose, p.source_bones, p.source_status,
        p.target, p.target_pose, p.target_bones, p.target_status, &p.map, &p.scale, PURR_IN_SCRATCH) == PURR_RETARGET_OK);
    purr_list expected = {0};
    PURR_REQUIRE(apply(&p, p.source_pose, &expected));
    purr_heaps heap = {0}, snapshot = {0};
    purr_text_use(&heap, NULL);
    purr_list input = {0}, output = {0}, plan = {0};
    const int32_t bigger = target_count + 10;
    purr_list_resize(&input, bigger, sizeof(purr_bone_transform), PURR_IN_MATCH);
    purr_list_resize(&output, bigger, sizeof(purr_bone_transform), PURR_IN_MATCH);
    purr_list_resize(&plan, purr_list_count(p.map) + 1, 1u, PURR_IN_MATCH);
    purr_list_resize(&input, source_count, sizeof(purr_bone_transform), PURR_IN_MATCH);
    purr_list_resize(&output, target_count, sizeof(purr_bone_transform), PURR_IN_MATCH);
    purr_list_resize(&plan, purr_list_count(p.map), 1u, PURR_IN_MATCH);
    for (int32_t i = 0; i < source_count; i++) *transform_at(input, i) = source_nodes[i].local;
    for (int32_t i = 0; i < target_count; i++) *transform_at(output, i) = target_nodes[i].local;
    for (int32_t i = 0; i < purr_list_count(p.map); i++)
        *(uint8_t *)purr_list_at_mut(plan, i, 1u) = *(const uint8_t *)purr_list_at(p.map, i, 1u);
    PURR_CHECK(purr_block_at(input.at)->b & PURR_LIST_CHUNKED);
    PURR_CHECK(purr_block_at(output.at)->b & PURR_LIST_CHUNKED);
    PURR_CHECK(purr_block_at(plan.at)->b & PURR_LIST_CHUNKED);
    purr_heaps_copy(&snapshot, &heap);
    const uint64_t before = purr_scratch_mark();
    PURR_REQUIRE(purr_retarget_apply(plan, p.source, input, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_MATCH));
    PURR_CHECK(purr_scratch_mark() == before);
    PURR_CHECK(transform_hash(output) == transform_hash(expected));
    for (int32_t i = 0; i < target_count; i++) {
        const purr_bone_transform *old = purr_list_read(&snapshot, output, i, sizeof *old);
        PURR_REQUIRE(old);
        PURR_CHECK(!memcmp(old, &target_nodes[i].local, sizeof *old));
    }
    purr_heaps_free(&snapshot); purr_heaps_free(&heap); purr_text_use(NULL, NULL);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_large_unused_positions_keep_full_validation_fallback)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false);
    test_rig target = humanoid(true, 2, 0.4f, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), output = {0};
    PURR_REQUIRE(apply(&p, animated, &output));
    const uint64_t reference = transform_hash(output);
    // This unused leaf exceeds the conservative fast proof, but its actual
    // global transform is finite. Full FK must accept it without changing output.
    const float huge = FLT_MAX / 32.0f;
    transform_at(animated, source.count - 1)->position = purr_f3(huge, 0, 0);
    PURR_REQUIRE(apply(&p, animated, &output));
    PURR_CHECK(transform_hash(output) == reference);
    // The target hierarchy also falls back for a large, still valid hip offset.
    PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(huge, 0, 0), 0, 1, 1, &output, PURR_IN_SCRATCH));
    PURR_CHECK(transform_at(output, target.role[PURR_HUMANOID_HIPS])->position.x == huge);
    const uint64_t before = transform_hash(output);
    // Both local positions are finite; only their unused global sum overflows.
    transform_at(animated, source.role[PURR_HUMANOID_SPINE])->position = purr_f3(FLT_MAX, 0, 0);
    transform_at(animated, source.count - 1)->position = purr_f3(FLT_MAX, 0, 0);
    PURR_CHECK(!apply(&p, animated, &output));
    PURR_CHECK(transform_hash(output) == before);
    target.nodes[target.count - 1].local.position.x = FLT_MAX * 0.75f;
    prepared large;
    PURR_REQUIRE(prepare(&source, &target, &large));
    PURR_CHECK(!purr_retarget_apply(large.map, large.source, large.source_pose, large.target, large.scale,
        purr_f3(FLT_MAX * 0.75f, 0, 0), 0, 1, 1, &output, PURR_IN_SCRATCH));
    PURR_CHECK(transform_hash(output) == before);
    // Static input scale and nonfinite values remain checked even in a skipped leaf.
    animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform));
    transform_at(animated, source.count - 1)->scale = purr_f3_splat(FLT_MAX);
    PURR_CHECK(!apply(&p, animated, &output));
    transform_at(animated, source.count - 1)->scale = purr_f3_splat(1);
    transform_at(animated, source.count - 1)->rotation.value.w = purr_f_from_bits(0x7fc00000u);
    PURR_CHECK(!apply(&p, animated, &output));
    PURR_CHECK(transform_hash(output) == before);
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_local_calibration_handles_nonunit_and_signed_quaternions)
{
    const uint64_t mark = purr_scratch_mark();
    test_rig source = humanoid(false, 1, 0, false);
    const test_rig target = humanoid(true, 1.3f, 0.4f, false);
    source.nodes[0].local.rotation = purr_axisangle_q(purr_f3(0, 1, 0), 0.8f);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list animated = purr_list_copy(p.source_pose, sizeof(purr_bone_transform)), expected = {0}, output = {0};
    const int32_t arm = source.role[PURR_HUMANOID_LEFT_UPPER_ARM];
    const purr_quaternion rotation = purr_euler_q(purr_f3(0.7f, -0.2f, 0.5f));
    transform_at(animated, arm)->rotation = rotation;
    PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(.1f, .2f, -.3f), 37, .7f, .8f, &expected, PURR_IN_SCRATCH));
    const float factors[] = {1e-30f, -1e-30f, 7.0f, -7.0f, 1e30f, -1e30f};
    for (uint32_t f = 0; f < sizeof factors / sizeof factors[0]; f++) {
        transform_at(animated, arm)->rotation.value = purr_mul_f4(rotation.value, purr_f4_splat(factors[f]));
        PURR_REQUIRE(purr_retarget_apply(p.map, p.source, animated, p.target, p.scale, purr_f3(.1f, .2f, -.3f), 37, .7f, .8f, &output, PURR_IN_SCRATCH));
        for (int role = PURR_HUMANOID_LEFT_UPPER_ARM; role <= PURR_HUMANOID_RIGHT_HAND; role++)
            PURR_CHECK(near3(model_position(p.target, output, target.role[role]), model_position(p.target, expected, target.role[role])));
        const purr_float4x4 a = purr_skinned_model(p.target, output, target.role[PURR_HUMANOID_LEFT_HAND]);
        const purr_float4x4 b = purr_skinned_model(p.target, expected, target.role[PURR_HUMANOID_LEFT_HAND]);
        PURR_CHECK(near3(purr_f3(a.c1.x, a.c1.y, a.c1.z), purr_f3(b.c1.x, b.c1.y, b.c1.z)));
    }
    purr_scratch_reset(mark);
}

PURR_TEST(retarget_rejects_forged_specializations_before_writing)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, .4f, false);
    prepared p;
    PURR_REQUIRE(prepare(&source, &target, &p));
    purr_list output = {0};
    PURR_REQUIRE(apply(&p, p.source_pose, &output));
    const uint64_t before = transform_hash(output);
    // White-box offsets pin validation of v3's private packed plan records.
    const uint32_t base = 136u + 12u * (uint32_t)source.count + 160u * (uint32_t)target.role[PURR_HUMANOID_LEFT_LOWER_ARM];
    const struct { uint32_t offset, bits; } edits[] = {
        {base + 4u, UINT32_MAX}, {base + 4u, INT32_MAX}, {base + 8u, UINT32_MAX},
        {base + 120u, UINT32_MAX - 1u}, {base + 120u, 0u}, {base + 128u, 0x7f800000u},
        {base + 124u, 2u}, {base, INT32_MAX},
        {136u + 12u * (uint32_t)source.role[PURR_HUMANOID_HIPS] + 8u, 0u}
    };
    for (uint32_t i = 0; i < sizeof edits / sizeof edits[0]; i++) {
        const uint64_t mutation_mark = purr_scratch_mark();
        purr_list corrupt = purr_list_copy(p.map, 1u);
        memcpy(purr_list_at_mut(corrupt, (int32_t)edits[i].offset, 1u), &edits[i].bits, sizeof edits[i].bits);
        const uint64_t staged = purr_scratch_mark();
        PURR_CHECK(!purr_retarget_apply(corrupt, p.source, p.source_pose, p.target, p.scale, purr_f3(0, 0, 0), 0, 1, 1, &output, PURR_IN_SCRATCH));
        PURR_CHECK(purr_scratch_mark() == staged);
        PURR_CHECK(transform_hash(output) == before);
        purr_scratch_reset(mutation_mark);
    }
    purr_scratch_reset(mark);
}

// A node of non-uniform scale no role or transfer needs (a part's geometry
// helper, an exporter's noisy IK bone), on either rig, is carried as it is:
// the same transfer as without it, its own local written unchanged. A role at
// or below one refuses map creation, an optional one is left out.
PURR_TEST(retarget_non_uniform_scale_where_no_role_needs_it)
{
    const uint32_t mark = purr_scratch_mark();
    const test_rig source = humanoid(false, 1, 0, false), target = humanoid(true, 2, 0, false);
    test_rig odd_source = source, odd_target = target;
    const int32_t helper = add_node(&odd_target, "Helmet_geometry", odd_target.role[PURR_HUMANOID_HEAD], purr_f3(0, 0.1f, 0));
    odd_target.nodes[helper].local.scale = purr_f3(1.06f, 1.08f, 1.68f);
    const int32_t ik = add_node(&odd_source, "ik_foot_r", 0, purr_f3(0.1f, 0, 0));
    odd_source.nodes[ik].local.scale = purr_f3(0.999934f, 1, 0.999995f);
    prepared plain, odd;
    PURR_REQUIRE(prepare(&source, &target, &plain));
    PURR_REQUIRE(prepare(&odd_source, &odd_target, &odd));
    purr_list animated = purr_list_copy(plain.source_pose, sizeof(purr_bone_transform));
    purr_list odd_animated = purr_list_copy(odd.source_pose, sizeof(purr_bone_transform));
    for (int32_t role = 0; role < PURR_HUMANOID_COUNT; role++) {
        if (source.role[role] <= 0) continue;
        const purr_quaternion turn = purr_euler_q(purr_f3(0.1f * (float)role, 0.05f, 0));
        transform_at(animated, source.role[role])->rotation = purr_mul_q(transform_at(animated, source.role[role])->rotation, turn);
        transform_at(odd_animated, source.role[role])->rotation = *(&transform_at(animated, source.role[role])->rotation);
    }
    purr_list a = {0}, b = {0};
    PURR_REQUIRE(apply(&plain, animated, &a));
    PURR_REQUIRE(apply(&odd, odd_animated, &b));
    for (int32_t i = 0; i < target.count; i++) PURR_CHECK(!memcmp(transform_at(a, i), transform_at(b, i), sizeof(purr_bone_transform)));
    PURR_CHECK(!memcmp(transform_at(b, helper), &odd_target.nodes[helper].local, sizeof(purr_bone_transform)));
    // A required role under non-uniform scale refuses; an optional one is left out
    test_rig scaled = target;
    scaled.nodes[scaled.role[PURR_HUMANOID_LEFT_LOWER_ARM]].local.scale = purr_f3(1, 1.001f, 1);
    prepared refused;
    PURR_CHECK(!prepare(&source, &scaled, &refused));
    int32_t optional = -1;
    for (int role = PURR_HUMANOID_LEFT_THUMB_PROXIMAL; role <= PURR_HUMANOID_RIGHT_LITTLE_DISTAL && optional < 0; role++)
        if (target.role[role] > 0) optional = role;
    if (optional >= 0) {
        test_rig finger = target;
        finger.nodes[finger.role[optional]].local.scale = purr_f3(1, 1.5f, 1);
        prepared kept;
        PURR_CHECK(prepare(&source, &finger, &kept));
    }
    purr_scratch_reset(mark);
}

// purr_skinned_models: every node's model matrix in one pass, the bits purr_skinned_model gives each, for a model
// held as owned bytes (the packed path is purrc_e2e_baked_poses'), with edits; empty for a pose of another count.
PURR_TEST(skinned_models_are_each_nodes_model_matrix)
{
    const uint64_t mark = purr_scratch_mark();
    const test_rig rig = humanoid(true, 1.2f, 0.4f, true);
    const purr_list data = model_of(&rig);
    purr_list pose = reference_of(&rig);
    for (int32_t i = 1; i < rig.count; i += 3) {
        purr_bone_transform *t = transform_at(pose, i);
        t->rotation = purr_euler_q(purr_f3(0.1f * (float)i, 0.05f * (float)i, -0.03f * (float)i));
        if (i % 2) t->scale = purr_f3(1.1f, 0.9f, 1.0f);
    }
    const purr_list models = purr_skinned_models(data, pose, PURR_IN_SCRATCH);
    PURR_REQUIRE(purr_list_count(models) == rig.count);
    int differ = 0;
    for (int32_t i = 0; i < rig.count; i++) {
        const purr_float4x4 one = purr_skinned_model(data, pose, i);
        const purr_float4x4 *all = purr_list_at(models, i, sizeof *all);
        differ += !all || memcmp(all, &one, sizeof one) != 0;
    }
    PURR_CHECK(differ == 0);
    const purr_list fewer = purr_list_from(purr_list_at(pose, 0, sizeof(purr_bone_transform)), rig.count - 1,
                                           sizeof(purr_bone_transform));
    PURR_CHECK(purr_list_count(purr_skinned_models(data, fewer, PURR_IN_SCRATCH)) == 0);
    PURR_CHECK(purr_list_count(purr_skinned_models((purr_list){0}, pose, PURR_IN_SCRATCH)) == 0);
    purr_scratch_reset(mark);
}
