// The C side of animator.purr: clip sampling, batched pose blending, and IK.
//
// A clip's samples are the bytes the Unity editor wrote for it, PURRCLIP:
//
//   "PURRCLIP"            8 bytes
//   version               uint32, 1
//   tracks, frames        uint32 each
//   flags                 uint32: 1 when it has root motion
//   then for each frame, for each track: position (3 floats), rotation
//   (4, x y z w), scale (3); then, with root motion, for each frame the
//   root's position (3) and rotation (4) from where it started.
//
// Little-endian, as every platform purr builds for. A sample is read with
// memcpy, so the bytes need no alignment. Bytes that aren't such a clip, or
// a track or frame it hasn't, are the rest pose of no clip: nothing moves,
// and nothing is read past the end.
//
// All floating-point math uses the framework's IEEE-754 operations in the
// exact same order as animator.purr's LocalPose / ModelPose / SolveIK, so
// results are bit-identical on native and web.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "purr/list.h"
#include "purr/math.h"
#include "purr/page.h"

enum { HEADER = 24, TRACK_FLOATS = 10, ROOT_FLOATS = 7, WS_INLINE = 256 };

// animator.purr's BonePose, Bone, IKGoal and LookAt, field for field
typedef struct bone_pose {
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 scale;
} bone_pose;
_Static_assert(sizeof(bone_pose) == 40, "bone_pose ABI changed");

typedef struct bone_set {
    int32_t bone;
    bone_pose pose;
} bone_set;
_Static_assert(sizeof(bone_set) == 44, "bone_set ABI changed");

typedef struct bone_rest {
    int32_t parent;
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 scale;
    int32_t mirror;
    purr_quaternion mirror_fix;
} bone_rest;
_Static_assert(sizeof(bone_rest) == 64, "bone_rest ABI changed");

typedef struct ik_goal {
    int32_t bone;
    purr_float3 position;
    float position_weight;
    purr_quaternion rotation;
    float rotation_weight;
    purr_float3 hint;
    float hint_weight;
} ik_goal;
_Static_assert(sizeof(ik_goal) == 56, "ik_goal ABI changed");

typedef struct look_at {
    purr_float3 position;
    float weight;
    float body_weight;
    float head_weight;
    float eyes_weight;
    float clamp_weight;
    int32_t head;
} look_at;
_Static_assert(sizeof(look_at) == 36, "look_at ABI changed");

typedef struct layer_play {
    int32_t state;
    float time;
    float last;
    float time_error;
    int32_t pacer;
    int32_t next;
    float next_time;
    float next_last;
    float next_error;
    int32_t next_pacer;
    int32_t transition;
    float elapsed_error;
    float elapsed;
    float duration;
    bool held;
    bool fresh;
    bool next_fresh;
    bool from_any;
    int32_t held_from;
    float held_from_time;
    int32_t held_to;
    float held_to_time;
    float held_weight;
    float since;
    float next_since;
    bool hidden;
    bool refers;
} layer_play;

typedef struct under_play {
    int32_t layer;
    int32_t state;
    float time;
    float last;
    float time_error;
    int32_t pacer;
    int32_t transition;
    float elapsed;
    float elapsed_error;
    float duration;
    float since;
    bool fresh;
    bool refers;
} under_play;
_Static_assert(sizeof(layer_play) == 92, "layer_play ABI changed");
_Static_assert(sizeof(under_play) == 48, "under_play ABI changed");

static bone_pose still(void)
{
    return (bone_pose){.rotation = {{0, 0, 0, 1}}, .scale = {1, 1, 1}};
}

static bone_pose rest_of(const bone_rest b)
{
    return (bone_pose){b.position, b.rotation, b.scale};
}

static uint32_t word(const uint8_t *at)
{
    uint32_t v;
    memcpy(&v, at, sizeof v);
    return v;
}

// Whether the bytes are a clip of `tracks` tracks and `frames` frames, with root motion if `rooted`
static int clip_ok(const uint8_t *bytes, const int32_t size, const int32_t tracks, const int32_t frames, const int rooted)
{
    if (!bytes || size < HEADER || tracks < 0 || frames <= 0 || memcmp(bytes, "PURRCLIP", 8) != 0) return 0;
    if (word(bytes + 8) != 1 || word(bytes + 12) != (uint32_t)tracks || word(bytes + 16) != (uint32_t)frames) return 0;
    const int has_root = (word(bytes + 20) & 1) != 0;
    if (rooted && !has_root) return 0;
    const int64_t floats = (int64_t)frames * tracks * TRACK_FLOATS + (has_root ? (int64_t)frames * ROOT_FLOATS : 0);
    return (int64_t)size >= HEADER + floats * (int64_t)sizeof(float);
}

static void read_floats(float *out, const uint8_t *bytes, const int64_t index, const int count)
{
    memcpy(out, bytes + HEADER + index * (int64_t)sizeof(float), (size_t)count * sizeof(float));
}

static purr_quaternion nlerp(const float *a, const float *b, const float t)
{
    const purr_quaternion qa = {{a[0], a[1], a[2], a[3]}};
    const purr_quaternion qb = {{b[0], b[1], b[2], b[3]}};
    return purr_nlerp_q(qa, qb, t);
}

static purr_float3 lerp3(const float *a, const float *b, const float t)
{
    return purr_f3(purr_lerp_f(a[0], b[0], t), purr_lerp_f(a[1], b[1], t), purr_lerp_f(a[2], b[2], t));
}

// The frames either side of `frame`, and how far it is between them
static int32_t between(const float frame, const int32_t frames, int32_t *next, float *t)
{
    float f = frame == frame ? frame : 0;
    if (f < 0) f = 0;
    if (f > (float)(frames - 1)) f = (float)(frames - 1);
    int32_t i = (int32_t)f;
    if (i > frames - 1) i = frames - 1;
    *next = i + 1 < frames ? i + 1 : i;
    *t = f - (float)i;
    return i;
}

static inline bone_pose sample_track_raw(const uint8_t *fa, const int32_t track)
{
    float a[TRACK_FLOATS];
    memcpy(a, fa + (size_t)track * TRACK_FLOATS * sizeof(float), sizeof a);
    return (bone_pose){purr_f3(a[0], a[1], a[2]), {{a[3], a[4], a[5], a[6]}}, purr_f3(a[7], a[8], a[9])};
}

static inline bone_pose sample_track_interp(const uint8_t *fa, const uint8_t *fb, const int32_t track, const float frac)
{
    float a[TRACK_FLOATS], b[TRACK_FLOATS];
    const size_t off = (size_t)track * TRACK_FLOATS * sizeof(float);
    memcpy(a, fa + off, sizeof a);
    memcpy(b, fb + off, sizeof b);
    return (bone_pose){lerp3(a, b, frac), nlerp(a + 3, b + 3, frac), lerp3(a + 7, b + 7, frac)};
}

static inline bone_pose sample_track_at(const uint8_t *fa, const uint8_t *fb, const int32_t track, const float frac)
{
    if (frac == 0.0f) return sample_track_raw(fa, track);
    if (frac >= 1.0f) return sample_track_raw(fb, track);
    return sample_track_interp(fa, fb, track, frac);
}

// A track's pose at a frame, between the samples either side
bone_pose animator_sample(const uint8_t *samples, const int32_t size, const int32_t tracks, const int32_t frames,
    const int32_t track, const float frame)
{
    if (!clip_ok(samples, size, tracks, frames, 0) || track < 0 || track >= tracks) return still();
    int32_t next;
    float t;
    const int32_t i = between(frame, frames, &next, &t);
    const uint8_t *fa = samples + HEADER + (int64_t)i * tracks * TRACK_FLOATS * (int64_t)sizeof(float);
    const uint8_t *fb = samples + HEADER + (int64_t)next * tracks * TRACK_FLOATS * (int64_t)sizeof(float);
    return sample_track_at(fa, fb, track, t);
}

// The root's way from where the clip started, at a frame
bone_pose animator_root(const uint8_t *samples, const int32_t size, const int32_t tracks, const int32_t frames,
    const float frame)
{
    bone_pose pose = still();
    pose.scale = purr_f3(0, 0, 0);
    if (!clip_ok(samples, size, tracks, frames, 1)) {
        pose.position = purr_f3(0, 0, 0);
        return pose;
    }
    int32_t next;
    float t;
    const int32_t i = between(frame, frames, &next, &t);
    const int64_t first = (int64_t)frames * tracks * TRACK_FLOATS;
    if (t == 0.0f) {
        float a[ROOT_FLOATS];
        read_floats(a, samples, first + (int64_t)i * ROOT_FLOATS, ROOT_FLOATS);
        pose.position = purr_f3(a[0], a[1], a[2]);
        pose.rotation = (purr_quaternion){{a[3], a[4], a[5], a[6]}};
        return pose;
    }
    if (t >= 1.0f) {
        float b[ROOT_FLOATS];
        read_floats(b, samples, first + (int64_t)next * ROOT_FLOATS, ROOT_FLOATS);
        pose.position = purr_f3(b[0], b[1], b[2]);
        pose.rotation = (purr_quaternion){{b[3], b[4], b[5], b[6]}};
        return pose;
    }
    float a[ROOT_FLOATS], b[ROOT_FLOATS];
    read_floats(a, samples, first + (int64_t)i * ROOT_FLOATS, ROOT_FLOATS);
    read_floats(b, samples, first + (int64_t)next * ROOT_FLOATS, ROOT_FLOATS);
    pose.position = lerp3(a, b, t);
    pose.rotation = nlerp(a + 3, b + 3, t);
    return pose;
}

// ---------------------------------------------------------------------------
// Batched pose sampling, layer blending and IK (thread-local workspace)

// The package's LayerBlending
enum { OVERRIDE, ADDITIVE, ADDITIVE_ON_PARENT, ADDITIVE_ON_MESH, OVERRIDE_ON_MESH };

typedef struct pose_ws {
    int32_t count;
    int32_t room;
    int32_t blending; // The layer's
    bool has_mask;
    bool has_share; // ...and whether its bones have shares of its weight
    bool pose_ready;
    bool single_leaf;
    int32_t acc_leaves;
    float acc_total;
    uint32_t gen;
    purr_float3 forward; // The controller's: where the object faces
    bone_rest *bones;
    bone_pose *pose;
    purr_float3 *acc_pos;
    purr_float4 *acc_rot;
    purr_float3 *acc_scale;
    uint8_t *mask;
    float *share;
    bone_pose *model;
    uint32_t *model_gen;
    // Inline storage for rigs up to WS_INLINE bones: zero heap allocation on every normal character
    bone_rest in_bones[WS_INLINE];
    bone_pose in_pose[WS_INLINE];
    purr_float3 in_acc_pos[WS_INLINE];
    purr_float4 in_acc_rot[WS_INLINE];
    purr_float3 in_acc_scale[WS_INLINE];
    uint8_t in_mask[WS_INLINE];
    float in_share[WS_INLINE];
    bone_pose in_model[WS_INLINE];
    uint32_t in_model_gen[WS_INLINE];
    void *heap;
} pose_ws;

static PURR_THREAD_LOCAL pose_ws ws;

static void ws_ensure(const int32_t count)
{
    if (count <= WS_INLINE) {
        ws.bones = ws.in_bones;
        ws.pose = ws.in_pose;
        ws.acc_pos = ws.in_acc_pos;
        ws.acc_rot = ws.in_acc_rot;
        ws.acc_scale = ws.in_acc_scale;
        ws.mask = ws.in_mask;
        ws.share = ws.in_share;
        ws.model = ws.in_model;
        ws.model_gen = ws.in_model_gen;
        return;
    }
    if (count > ws.room) {
        int32_t next = ws.room ? ws.room * 2 : 512;
        while (next < count) next *= 2;
        const size_t n = (size_t)next;
        const size_t total = n * (sizeof(bone_rest) + sizeof(bone_pose) * 2 + sizeof(purr_float3) * 2 + sizeof(purr_float4)
                                  + sizeof(uint32_t) + sizeof(float) + 1);
        free(ws.heap);
        ws.heap = purr_alloc(total);
        ws.room = next;
    }
    uint8_t *p = (uint8_t *)ws.heap;
    const size_t n = (size_t)ws.room;
    ws.bones = (bone_rest *)(void *)p; p += n * sizeof(bone_rest);
    ws.pose = (bone_pose *)(void *)p; p += n * sizeof(bone_pose);
    ws.model = (bone_pose *)(void *)p; p += n * sizeof(bone_pose);
    ws.acc_pos = (purr_float3 *)(void *)p; p += n * sizeof(purr_float3);
    ws.acc_scale = (purr_float3 *)(void *)p; p += n * sizeof(purr_float3);
    ws.acc_rot = (purr_float4 *)(void *)p; p += n * sizeof(purr_float4);
    ws.model_gen = (uint32_t *)(void *)p; p += n * sizeof(uint32_t);
    ws.share = (float *)(void *)p; p += n * sizeof(float);
    ws.mask = p;
}

static inline void ensure_pose_ready(void)
{
    if (ws.pose_ready) return;
    const int32_t count = ws.count;
    for (int32_t b = 0; b < count; b++) ws.pose[b] = rest_of(ws.bones[b]);
    ws.pose_ready = true;
}

void animator_pose_begin(const bone_rest *bones, const int32_t count)
{
    if (!bones || count <= 0) {
        ws.count = 0;
        ws.pose_ready = true;
        return;
    }
    ws_ensure(count);
    ws.count = count;
    ws.pose_ready = false;
    memcpy(ws.bones, bones, (size_t)count * sizeof *bones);
}

void animator_pose_layer_begin(const bool *masks, const int32_t mask_count, const int32_t first_mask, const float *shares,
    const int32_t share_count, const int32_t first_share, const int32_t leaf_count, const int32_t blending)
{
    const int32_t count = ws.count;
    ws.blending = blending;
    ws.acc_total = 0.0f;
    ws.acc_leaves = 0;
    ws.single_leaf = leaf_count == 1;
    if (count <= 0) return;
    if (first_mask >= 0) {
        ws.has_mask = true;
        for (int32_t b = 0; b < count; b++) {
            const int32_t idx = first_mask + b;
            ws.mask[b] = (masks && idx >= 0 && idx < mask_count && masks[idx]) ? 1u : 0u;
        }
    } else {
        ws.has_mask = false;
    }
    ws.has_share = first_share >= 0 || blending == OVERRIDE_ON_MESH;
    if (!ws.has_share) return;
    for (int32_t b = 0; b < count; b++) {
        const int32_t idx = first_share + b;
        const bool in = !ws.has_mask || ws.mask[b];
        ws.share[b] = !in ? 0.0f : first_share < 0 ? 1.0f : shares && idx < share_count ? purr_saturate_f(shares[idx]) : 0.0f;
    }
    // The bones it leaves be are part of how the ones under them are turned
    if (blending == OVERRIDE_ON_MESH) ws.has_mask = false;
}

static inline bone_pose no_difference(void)
{
    return (bone_pose){.rotation = purr_identity_q()};
}

static float clip_frame(const float length_raw, const bool loop, const float rate, const int32_t frames, const float time)
{
    const float length = purr_max_f(length_raw, 0.0f);
    float t = time;
    if (loop && length > 0.0f) t = t - purr_floor_f(t / length) * length;
    t = purr_clamp_f(t, 0.0f, length);
    return purr_min_f(t * rate, (float)(frames - 1));
}

static bone_pose sample_bone_at(const bone_rest rest, const int32_t bone, const uint8_t *fa, const uint8_t *fb,
    const bool ok, const int32_t tracks, const int32_t frames, const int32_t *track_of, const int32_t track_of_count,
    const float frac)
{
    const int32_t track = (track_of && bone >= 0 && bone < track_of_count) ? track_of[bone] : -1;
    if (track < 0 || frames <= 0) return rest_of(rest);
    if (!ok || track >= tracks) return still();
    return sample_track_at(fa, fb, track, frac);
}

static bone_pose sample_leaf_at(const int32_t bone, const uint8_t *fa, const uint8_t *fb, const bool ok,
    const int32_t tracks, const int32_t frames, const int32_t *track_of, const int32_t track_of_count,
    const float frac, const bool mirror)
{
    const bone_rest b = ws.bones[bone];
    if (!mirror || b.mirror < 0)
        return sample_bone_at(b, bone, fa, fb, ok, tracks, frames, track_of, track_of_count, frac);
    const bone_rest mb = (uint32_t)b.mirror < (uint32_t)ws.count ? ws.bones[b.mirror] : (bone_rest){0};
    const bone_pose p = sample_bone_at(mb, b.mirror, fa, fb, ok, tracks, frames, track_of, track_of_count, frac);
    const purr_quaternion pfix = (uint32_t)b.parent < (uint32_t)ws.count ? ws.bones[b.parent].mirror_fix : purr_identity_q();
    const purr_quaternion unfix = purr_inverse_q(pfix);
    const purr_float3 rpos = {-p.position.x, p.position.y, p.position.z};
    const purr_quaternion rrot = {{p.rotation.value.x, -p.rotation.value.y, -p.rotation.value.z, p.rotation.value.w}};
    return (bone_pose){
        purr_rotate_q(unfix, rpos),
        purr_normalize_q(purr_mul_q(purr_mul_q(unfix, rrot), b.mirror_fix)),
        p.scale,
    };
}

void animator_pose_accumulate(const uint8_t *samples, const int32_t size, const int32_t tracks, const int32_t frames,
    const float length_raw, const bool loop, const float rate, const int32_t *track_of, const int32_t track_of_count,
    const float time, const float weight, const bool mirrored)
{
    const int32_t count = ws.count;
    const bool additive = ws.blending == ADDITIVE;
    const bool difference = ws.blending == ADDITIVE_ON_PARENT || ws.blending == ADDITIVE_ON_MESH;
    const bool mirror = mirrored && !difference;
    if (count <= 0) return;
    const bool ok = clip_ok(samples, size, tracks, frames, 0) != 0;
    const uint8_t *fa = NULL, *fb = NULL;
    float frac = 0.0f;
    if (ok) {
        int32_t next;
        const int32_t i = between(clip_frame(length_raw, loop, rate, frames, time), frames, &next, &frac);
        fa = samples + HEADER + (int64_t)i * tracks * TRACK_FLOATS * (int64_t)sizeof(float);
        fb = samples + HEADER + (int64_t)next * tracks * TRACK_FLOATS * (int64_t)sizeof(float);
    }
    const bool first = ws.acc_leaves == 0;
    const purr_float3 w3 = purr_f3_splat(weight);
    const purr_float4 w4 = purr_f4_splat(weight);
    if (!mirror && !additive && !difference && !ws.has_mask) {
        // Common fast path: unmasked, non-mirrored override layer
        const bool exact = ok && (frac == 0.0f || frac >= 1.0f);
        const uint8_t *fexact = frac >= 1.0f ? fb : fa;
        if (first && ws.single_leaf) {
            if (exact) {
                for (int32_t b = 0; b < count; b++) {
                    const int32_t track = (track_of && b < track_of_count) ? track_of[b] : -1;
                    bone_pose p;
                    if (track < 0 || frames <= 0) p = rest_of(ws.bones[b]);
                    else if (track >= tracks) p = still();
                    else p = sample_track_raw(fexact, track);
                    ws.acc_pos[b] = p.position;
                    ws.acc_rot[b] = p.rotation.value;
                    ws.acc_scale[b] = p.scale;
                }
            } else {
                for (int32_t b = 0; b < count; b++) {
                    const int32_t track = (track_of && b < track_of_count) ? track_of[b] : -1;
                    bone_pose p;
                    if (track < 0 || frames <= 0) p = rest_of(ws.bones[b]);
                    else if (!ok || track >= tracks) p = still();
                    else p = sample_track_interp(fa, fb, track, frac);
                    ws.acc_pos[b] = p.position;
                    ws.acc_rot[b] = p.rotation.value;
                    ws.acc_scale[b] = p.scale;
                }
            }
        } else if (first) {
            if (exact) {
                for (int32_t b = 0; b < count; b++) {
                    const int32_t track = (track_of && b < track_of_count) ? track_of[b] : -1;
                    bone_pose p;
                    if (track < 0 || frames <= 0) p = rest_of(ws.bones[b]);
                    else if (track >= tracks) p = still();
                    else p = sample_track_raw(fexact, track);
                    ws.acc_pos[b] = purr_mul_f3(p.position, w3);
                    ws.acc_rot[b] = purr_mul_f4(p.rotation.value, w4);
                    ws.acc_scale[b] = purr_mul_f3(p.scale, w3);
                }
            } else {
                for (int32_t b = 0; b < count; b++) {
                    const int32_t track = (track_of && b < track_of_count) ? track_of[b] : -1;
                    bone_pose p;
                    if (track < 0 || frames <= 0) p = rest_of(ws.bones[b]);
                    else if (!ok || track >= tracks) p = still();
                    else p = sample_track_interp(fa, fb, track, frac);
                    ws.acc_pos[b] = purr_mul_f3(p.position, w3);
                    ws.acc_rot[b] = purr_mul_f4(p.rotation.value, w4);
                    ws.acc_scale[b] = purr_mul_f3(p.scale, w3);
                }
            }
        } else if (exact) {
            for (int32_t b = 0; b < count; b++) {
                const int32_t track = (track_of && b < track_of_count) ? track_of[b] : -1;
                bone_pose p;
                if (track < 0 || frames <= 0) p = rest_of(ws.bones[b]);
                else if (track >= tracks) p = still();
                else p = sample_track_raw(fexact, track);
                purr_float4 q = p.rotation.value;
                if (purr_dot_f4(q, ws.acc_rot[b]) < 0.0f) q = purr_neg_f4(q);
                ws.acc_pos[b] = purr_add_f3(ws.acc_pos[b], purr_mul_f3(p.position, w3));
                ws.acc_rot[b] = purr_add_f4(ws.acc_rot[b], purr_mul_f4(q, w4));
                ws.acc_scale[b] = purr_add_f3(ws.acc_scale[b], purr_mul_f3(p.scale, w3));
            }
        } else {
            for (int32_t b = 0; b < count; b++) {
                const int32_t track = (track_of && b < track_of_count) ? track_of[b] : -1;
                bone_pose p;
                if (track < 0 || frames <= 0) p = rest_of(ws.bones[b]);
                else if (!ok || track >= tracks) p = still();
                else p = sample_track_interp(fa, fb, track, frac);
                purr_float4 q = p.rotation.value;
                if (purr_dot_f4(q, ws.acc_rot[b]) < 0.0f) q = purr_neg_f4(q);
                ws.acc_pos[b] = purr_add_f3(ws.acc_pos[b], purr_mul_f3(p.position, w3));
                ws.acc_rot[b] = purr_add_f4(ws.acc_rot[b], purr_mul_f4(q, w4));
                ws.acc_scale[b] = purr_add_f3(ws.acc_scale[b], purr_mul_f3(p.scale, w3));
            }
        }
        ws.acc_leaves++;
        ws.acc_total = ws.acc_total + weight;
        return;
    }
    const uint8_t *rfa = NULL, *rfb = NULL;
    float rfrac = 0.0f;
    if (additive && ok) {
        int32_t rnext;
        const int32_t ri = between(clip_frame(length_raw, loop, rate, frames, 0.0f), frames, &rnext, &rfrac);
        rfa = samples + HEADER + (int64_t)ri * tracks * TRACK_FLOATS * (int64_t)sizeof(float);
        rfb = samples + HEADER + (int64_t)rnext * tracks * TRACK_FLOATS * (int64_t)sizeof(float);
    }
    for (int32_t b = 0; b < count; b++) {
        if (ws.has_mask && !ws.mask[b]) continue;
        bone_pose p = sample_leaf_at(b, fa, fb, ok, tracks, frames, track_of, track_of_count, frac, mirror);
        if (difference && (!track_of || b >= track_of_count || track_of[b] < 0 || !ok)) p = no_difference();
        if (additive) {
            const bone_pose ref = sample_leaf_at(b, rfa, rfb, ok, tracks, frames, track_of, track_of_count, rfrac, mirror);
            p.position = purr_sub_f3(p.position, ref.position);
            p.rotation = purr_mul_q(purr_inverse_q(ref.rotation), p.rotation);
            p.scale = purr_sub_f3(p.scale, ref.scale);
        }
        if (first && ws.single_leaf) {
            ws.acc_pos[b] = p.position;
            ws.acc_rot[b] = p.rotation.value;
            ws.acc_scale[b] = p.scale;
        } else if (first) {
            ws.acc_pos[b] = purr_mul_f3(p.position, w3);
            ws.acc_rot[b] = purr_mul_f4(p.rotation.value, w4);
            ws.acc_scale[b] = purr_mul_f3(p.scale, w3);
        } else {
            purr_float4 q = p.rotation.value;
            if (purr_dot_f4(q, ws.acc_rot[b]) < 0.0f) q = purr_neg_f4(q);
            ws.acc_pos[b] = purr_add_f3(ws.acc_pos[b], purr_mul_f3(p.position, w3));
            ws.acc_rot[b] = purr_add_f4(ws.acc_rot[b], purr_mul_f4(q, w4));
            ws.acc_scale[b] = purr_add_f3(ws.acc_scale[b], purr_mul_f3(p.scale, w3));
        }
    }
    ws.acc_leaves++;
    ws.acc_total = ws.acc_total + weight;
}

// What the layer's clips come to on a bone
static inline bone_pose blended_bone(const int32_t b, const float total, const bool single, const bool additive)
{
    if (total <= 0.0f) return additive ? no_difference() : rest_of(ws.bones[b]);
    if (single) return (bone_pose){ws.acc_pos[b], {ws.acc_rot[b]}, ws.acc_scale[b]};
    if (total == 1.0f) {
        const purr_float4 r = ws.acc_rot[b];
        return (bone_pose){ws.acc_pos[b], purr_normalize_q(purr_q(r.x, r.y, r.z, r.w)), ws.acc_scale[b]};
    }
    const purr_float3 t3 = purr_f3_splat(total);
    const purr_float4 r = purr_div_f4(ws.acc_rot[b], purr_f4_splat(total));
    return (bone_pose){
        purr_div_f3(ws.acc_pos[b], t3),
        purr_normalize_q(purr_q(r.x, r.y, r.z, r.w)),
        purr_div_f3(ws.acc_scale[b], t3),
    };
}

static inline purr_float3 grown(const purr_float3 scale, const purr_float3 by, const float w)
{
    return purr_mul_f3(scale, purr_add_f3(purr_f3_splat(1.0f), purr_mul_f3(by, purr_f3_splat(w))));
}

// A layer whose rotations are the object's, not the parent's: every bone's as the layers below have it (ws.model's),
// then as this one leaves it (ws.acc_rot), then back on its parent's. A bone it leaves be keeps how it's turned in the
// object, whatever its parents do. Bones come after their parents
static void mesh_layer_end(const float w, const float total, const bool single)
{
    const int32_t count = ws.count;
    const bool additive = ws.blending == ADDITIVE_ON_MESH;
    ensure_pose_ready();
    for (int32_t b = 0; b < count; b++) {
        const int32_t p = ws.bones[b].parent;
        const bool child = p >= 0 && p < b;
        const float s = (ws.has_mask && !ws.mask[b] ? 0.0f : 1.0f) * (ws.has_share ? ws.share[b] : 1.0f) * w;
        bone_pose *pose = &ws.pose[b];
        purr_quaternion own = child ? purr_mul_q(ws.model[p].rotation, pose->rotation) : pose->rotation;
        ws.model[b].rotation = own;
        // A bone outside the mask was never added up
        const bone_pose blended = additive && s <= 0.0f ? no_difference() : blended_bone(b, total, single, additive);
        if (additive) {
            if (s > 0.0f) {
                own = purr_normalize_q(purr_mul_q(s >= 1.0f ? blended.rotation : purr_nlerp_q(purr_identity_q(), blended.rotation, s), own));
                pose->position = purr_add_f3(pose->position, purr_mul_f3(blended.position, purr_f3_splat(s)));
                pose->scale = grown(pose->scale, blended.scale, s);
            }
            ws.acc_rot[b] = own.value;
        } else {
            // The layer's own, on its own parents: read by the bones under it before what it's left as takes its place
            ws.acc_pos[b] = blended.position;
            ws.acc_scale[b] = blended.scale;
            ws.acc_rot[b] = (child ? purr_mul_q((purr_quaternion){ws.acc_rot[p]}, blended.rotation) : blended.rotation).value;
        }
    }
    for (int32_t b = 0; !additive && b < count; b++) {
        const float s = ws.share[b] * w;
        if (s <= 0.0f) {
            ws.acc_rot[b] = ws.model[b].rotation.value;
            continue;
        }
        bone_pose *pose = &ws.pose[b];
        const purr_quaternion turned = {ws.acc_rot[b]};
        ws.acc_rot[b] = (s >= 1.0f ? purr_normalize_q(turned) : purr_nlerp_q(ws.model[b].rotation, turned, s)).value;
        pose->position = s >= 1.0f ? ws.acc_pos[b] : purr_lerp_f3(pose->position, ws.acc_pos[b], purr_f3_splat(s));
        pose->scale = s >= 1.0f ? ws.acc_scale[b] : purr_lerp_f3(pose->scale, ws.acc_scale[b], purr_f3_splat(s));
    }
    for (int32_t b = 0; b < count; b++) {
        const int32_t p = ws.bones[b].parent;
        const purr_quaternion own = {ws.acc_rot[b]};
        ws.pose[b].rotation = purr_normalize_q(p >= 0 && p < b ? purr_mul_q(purr_inverse_q((purr_quaternion){ws.acc_rot[p]}), own) : own);
    }
}

void animator_pose_layer_end(const float w)
{
    const int32_t count = ws.count;
    if (count <= 0 || w <= 0.0f) return;
    const float total = ws.acc_total;
    const bool single = ws.single_leaf && ws.acc_leaves == 1 && total > 0.0f;
    if (ws.blending == ADDITIVE_ON_MESH || ws.blending == OVERRIDE_ON_MESH) {
        mesh_layer_end(w, total, single);
        return;
    }
    const bool additive = ws.blending != OVERRIDE;
    const bool unit_total = total == 1.0f;
    const bool full_w = w >= 1.0f && !ws.has_share;
    if (!additive && full_w && !ws.has_mask) {
        if (single) {
            for (int32_t b = 0; b < count; b++) {
                ws.pose[b] = (bone_pose){ws.acc_pos[b], {ws.acc_rot[b]}, ws.acc_scale[b]};
            }
            ws.pose_ready = true;
            return;
        }
        if (total > 0.0f) {
            if (unit_total) {
                for (int32_t b = 0; b < count; b++) {
                    const purr_float4 r = ws.acc_rot[b];
                    ws.pose[b] = (bone_pose){ws.acc_pos[b], purr_normalize_q(purr_q(r.x, r.y, r.z, r.w)), ws.acc_scale[b]};
                }
            } else {
                const purr_float3 t3 = purr_f3_splat(total);
                const purr_float4 t4 = purr_f4_splat(total);
                for (int32_t b = 0; b < count; b++) {
                    const purr_float4 r = purr_div_f4(ws.acc_rot[b], t4);
                    ws.pose[b] = (bone_pose){
                        purr_div_f3(ws.acc_pos[b], t3),
                        purr_normalize_q(purr_q(r.x, r.y, r.z, r.w)),
                        purr_div_f3(ws.acc_scale[b], t3),
                    };
                }
            }
            ws.pose_ready = true;
            return;
        }
    }
    ensure_pose_ready();
    for (int32_t b = 0; b < count; b++) {
        if (ws.has_mask && !ws.mask[b]) continue;
        const float share = ws.has_share ? w * ws.share[b] : w;
        if (share <= 0.0f) continue;
        const bone_pose blended = blended_bone(b, total, single, additive);
        const purr_float3 w3 = purr_f3_splat(share);
        bone_pose pose = ws.pose[b];
        if (ws.blending == ADDITIVE_ON_PARENT) {
            pose.position = purr_add_f3(pose.position, purr_mul_f3(blended.position, w3));
            pose.rotation = purr_normalize_q(purr_mul_q(share >= 1.0f ? blended.rotation
                : purr_nlerp_q(purr_identity_q(), blended.rotation, share), pose.rotation));
            pose.scale = grown(pose.scale, blended.scale, share);
        } else if (additive) {
            if (share >= 1.0f) {
                pose.position = purr_add_f3(pose.position, blended.position);
                pose.rotation = purr_normalize_q(purr_mul_q(pose.rotation, blended.rotation));
                pose.scale = purr_add_f3(pose.scale, blended.scale);
            } else {
                pose.position = purr_add_f3(pose.position, purr_mul_f3(blended.position, w3));
                pose.rotation = purr_normalize_q(purr_mul_q(pose.rotation, purr_nlerp_q(purr_identity_q(), blended.rotation, share)));
                pose.scale = purr_add_f3(pose.scale, purr_mul_f3(blended.scale, w3));
            }
        } else if (share >= 1.0f) {
            pose = blended;
        } else {
            pose.position = purr_lerp_f3(pose.position, blended.position, w3);
            pose.rotation = purr_nlerp_q(pose.rotation, blended.rotation, share);
            pose.scale = purr_lerp_f3(pose.scale, blended.scale, w3);
        }
        ws.pose[b] = pose;
    }
}

// The bones code moved, over what plays and its IK
void animator_pose_set(const bone_set *sets, const int32_t count)
{
    ensure_pose_ready();
    for (int32_t i = 0; sets && i < count; i++) {
        if (sets[i].bone >= 0 && sets[i].bone < ws.count) ws.pose[sets[i].bone] = sets[i].pose;
    }
}

void animator_pose_finish(purr_list_out *out)
{
    const int32_t count = ws.count;
    if (count <= 0) {
        purr_list_out_count(out, 0);
        return;
    }
    ensure_pose_ready();
    void *room = purr_list_out_room(out, (uint32_t)count);
    if (room) memcpy(room, ws.pose, (size_t)count * sizeof(bone_pose));
    purr_list_out_count(out, room ? (uint32_t)count : 0);
}

// ---------------------------------------------------------------------------
// IK in C: exact same math and order as animator.purr's SolveIK

typedef struct limb_bones {
    int32_t upper, lower, end;
    purr_float3 bend;
} limb_bones;

static inline bool valid_bone(const int32_t bone)
{
    return bone >= 0 && bone < ws.count;
}

static inline int32_t human_bone(const int32_t *human, const int32_t human_count, const int32_t id)
{
    return (human && id >= 0 && id < human_count) ? human[id] : -1;
}

static bool above_bone(const int32_t above, const int32_t bone)
{
    int32_t b = valid_bone(bone) ? ws.bones[bone].parent : -1;
    for (int32_t depth = 0; depth < 256 && b >= 0; depth++) {
        if (b == above) return true;
        b = valid_bone(b) ? ws.bones[b].parent : -1;
    }
    return false;
}

static limb_bones limb_of(const int32_t *human, const int32_t human_count, const int32_t end)
{
    const limb_bones none = {-1, -1, -1, ws.forward};
    if (!valid_bone(end)) return none;
    limb_bones limb = {-1, ws.bones[end].parent, end, ws.forward};
    if (valid_bone(limb.lower)) limb.upper = ws.bones[limb.lower].parent;
    for (int32_t g = 0; g < 4; g++) {
        const int32_t h = g < 2 ? 5 + g : 15 + g;
        if (human_bone(human, human_count, h) != end) continue;
        limb.lower = human_bone(human, human_count, h - 2);
        limb.upper = human_bone(human, human_count, h - 4);
        if (g >= 2) limb.bend = purr_mul_f3(ws.forward, purr_f3_splat(-1.0f));
    }
    if (!valid_bone(limb.upper) || !valid_bone(limb.lower) || !above_bone(limb.lower, end) || !above_bone(limb.upper, limb.lower))
        return none;
    return limb;
}

// A turn under what is scaled by `scale`, as animator.purr's Mirrored
static inline purr_quaternion mirrored(const purr_float3 scale, const purr_quaternion turn)
{
    if (scale.x >= 0.0f && scale.y >= 0.0f && scale.z >= 0.0f) return turn;
    const float x = scale.x < 0.0f ? -1.0f : 1.0f, y = scale.y < 0.0f ? -1.0f : 1.0f, z = scale.z < 0.0f ? -1.0f : 1.0f;
    const float all = x * y * z;
    const purr_float4 q = turn.value;
    return purr_q(q.x * (x * all), q.y * (y * all), q.z * (z * all), q.w);
}

static inline bone_pose composed(const bone_pose parent, const bone_pose local)
{
    return (bone_pose){
        purr_add_f3(parent.position, purr_rotate_q(parent.rotation, purr_mul_f3(parent.scale, local.position))),
        purr_mul_q(parent.rotation, mirrored(parent.scale, local.rotation)),
        purr_mul_f3(parent.scale, local.scale),
    };
}

static void ensure_model_slow(const int32_t bone)
{
    const int32_t p = ws.bones[bone].parent;
    if (p >= 0 && p < bone && ws.model_gen[p] != ws.gen) ensure_model_slow(p);
    ws.model[bone] = p >= 0 && p < bone ? composed(ws.model[p], ws.pose[bone]) : ws.pose[bone];
    ws.model_gen[bone] = ws.gen;
}

static inline void ensure_model(const int32_t bone)
{
    if (ws.model_gen[bone] == ws.gen) return;
    int32_t chain[64];
    int32_t n = 0;
    int32_t b = bone;
    while (ws.model_gen[b] != ws.gen) {
        if (n == 64) {
            ensure_model_slow(b);
            break;
        }
        chain[n++] = b;
        const int32_t p = ws.bones[b].parent;
        if (!(p >= 0 && p < b)) break;
        b = p;
    }
    for (int32_t i = n - 1; i >= 0; i--) {
        const int32_t x = chain[i];
        const int32_t p = ws.bones[x].parent;
        ws.model[x] = p >= 0 && p < x ? composed(ws.model[p], ws.pose[x]) : ws.pose[x];
        ws.model_gen[x] = ws.gen;
    }
}

static inline purr_quaternion parent_rot(const int32_t bone)
{
    const int32_t p = ws.bones[bone].parent;
    if (p >= 0 && p < bone) {
        ensure_model(p);
        return ws.model[p].rotation;
    }
    return purr_identity_q();
}

static inline void set_local_rot(const int32_t bone, const purr_quaternion parent, const purr_quaternion rotation)
{
    const int32_t p = ws.bones[bone].parent;
    const purr_quaternion turn = purr_mul_q(purr_inverse_q(parent), rotation);
    // (every caller has asked for its parent's pose, whose scale no turn of the object's changes)
    ws.pose[bone].rotation = purr_normalize_q(p >= 0 && p < bone ? mirrored(ws.model[p].scale, turn) : turn);
}

static inline void invalidate_model(void)
{
    ws.gen++;
    if (ws.gen == 0u) {
        memset(ws.model_gen, 0, (size_t)ws.count * sizeof(uint32_t));
        ws.gen = 1u;
    }
}

static bool any_goal_under(const int32_t root, const ik_goal *goals, const int32_t from, const int32_t goal_count)
{
    for (int32_t j = from; j < goal_count; j++) {
        if (purr_saturate_f(goals[j].position_weight) <= 0.0f && purr_saturate_f(goals[j].rotation_weight) <= 0.0f) continue;
        const int32_t b = goals[j].bone;
        if (b == root || above_bone(root, b)) return true;
    }
    return false;
}

static purr_quaternion part_q(const purr_quaternion q, const float part)
{
    if (part >= 1.0f) return q;
    const purr_float4 v = q.value;
    const purr_float3 axis = {v.x, v.y, v.z};
    const float sine = purr_length_f3(axis);
    if (sine <= 0.0f || part <= 0.0f) return purr_identity_q();
    const float angle = 2.0f * purr_atan2_f(sine, v.w);
    return purr_axisangle_q(purr_div_f3(axis, purr_f3_splat(sine)), angle * part);
}

static purr_quaternion clamped_q(const purr_quaternion q, const float limit)
{
    const purr_float4 v = q.value;
    const float angle = 2.0f * purr_atan2_f(purr_length_f3((purr_float3){v.x, v.y, v.z}), v.w);
    return angle > limit ? part_q(q, limit / angle) : q;
}

static purr_quaternion rest_rotation(const int32_t bone)
{
    purr_quaternion r = ws.bones[bone].rotation;
    int32_t parent = ws.bones[bone].parent;
    for (int32_t depth = 0; depth < 256 && parent >= 0; depth++) {
        if (!valid_bone(parent)) break;
        r = purr_mul_q(ws.bones[parent].rotation, mirrored(ws.bones[parent].scale, r));
        parent = ws.bones[parent].parent;
    }
    return r;
}

static purr_float3 facing_of(const int32_t bone)
{
    ensure_model(bone);
    return purr_rotate_q(purr_mul_q(ws.model[bone].rotation, purr_inverse_q(rest_rotation(bone))), ws.forward);
}

static int32_t look_body_bone(const int32_t *human, const int32_t human_count, const int32_t i, const int32_t head)
{
    const int32_t b = human_bone(human, human_count, i == 0 ? 7 : i == 1 ? 8 : 54);
    return valid_bone(b) && b != head && above_bone(b, head) ? b : -1;
}

static void solve_look_in_ws(const look_at look, const int32_t *human, const int32_t human_count,
    const ik_goal *goals, const int32_t goal_count)
{
    const float w = purr_saturate_f(look.weight);
    const int32_t head = look.head >= 0 ? look.head : human_bone(human, human_count, 10);
    if (!valid_bone(head)) return;
    const float limit = (1.0f - purr_saturate_f(look.clamp_weight)) * PURR_PI_F;
    const purr_float3 facing = facing_of(head);
    const purr_float3 way = purr_rotate_q(clamped_q(purr_fromto_q(facing, purr_sub_f3(look.position, ws.model[head].position)), limit), facing);
    int32_t top = -1;
    purr_quaternion body = purr_identity_q();
    const float body_weight = purr_saturate_f(look.body_weight) * w;
    if (look.head < 0 && body_weight > 0.0f) {
        int32_t bcount = 0;
        for (int32_t i = 0; i < 3; i++)
            if (look_body_bone(human, human_count, i, head) >= 0) bcount += 1;
        const purr_quaternion turn = part_q(purr_fromto_q(facing, way), body_weight / (float)(bcount > 1 ? bcount : 1));
        for (int32_t i = 0; i < 3; i++) {
            const int32_t b = look_body_bone(human, human_count, i, head);
            if (b < 0) continue;
            ensure_model(b);
            set_local_rot(b, parent_rot(b), purr_mul_q(turn, ws.model[b].rotation));
            body = purr_mul_q(turn, body);
            if (top < 0 || b < top) top = b;
        }
    }
    const float head_weight = purr_saturate_f(look.head_weight) * w;
    if (head_weight > 0.0f) {
        const purr_quaternion q = part_q(purr_fromto_q(purr_rotate_q(body, facing), way), head_weight);
        set_local_rot(head, purr_mul_q(body, parent_rot(head)), purr_mul_q(purr_mul_q(q, body), ws.model[head].rotation));
        if (top < 0) top = head;
    }
    if (top >= 0) invalidate_model();
    const float eyes = purr_saturate_f(look.eyes_weight) * w;
    if (look.head < 0 && eyes > 0.0f) {
        for (int32_t i = 0; i < 2; i++) {
            const int32_t eye = human_bone(human, human_count, 21 + i);
            if (!valid_bone(eye)) continue;
            const purr_float3 eye_facing = facing_of(eye);
            const purr_quaternion q = clamped_q(purr_fromto_q(eye_facing, purr_sub_f3(look.position, ws.model[eye].position)), limit);
            set_local_rot(eye, parent_rot(eye), purr_mul_q(part_q(q, eyes), ws.model[eye].rotation));
            const int32_t other = i == 0 ? human_bone(human, human_count, 22) : -1;
            if ((valid_bone(other) && (other == eye || above_bone(eye, other))) || any_goal_under(eye, goals, 0, goal_count))
                invalidate_model();
        }
    }
}

static void solve_goal_in_ws(const ik_goal g, const int32_t *human, const int32_t human_count,
    const ik_goal *goals, const int32_t next_goal, const int32_t goal_count)
{
    const limb_bones limb = limb_of(human, human_count, g.bone);
    if (limb.end < 0) return;
    const float pw = purr_saturate_f(g.position_weight);
    const float rw = purr_saturate_f(g.rotation_weight);
    ensure_model(limb.end);
    ensure_model(limb.lower);
    ensure_model(limb.upper);
    purr_quaternion bend = purr_identity_q();
    purr_quaternion swing = purr_identity_q();
    if (pw > 0.0f) {
        const purr_float3 top = ws.model[limb.upper].position;
        const purr_float3 middle = ws.model[limb.lower].position;
        const purr_float3 end = ws.model[limb.end].position;
        const purr_float3 target = pw >= 1.0f ? g.position : purr_lerp_f3(end, g.position, purr_f3_splat(pw));
        const float upper_len = purr_length_f3(purr_sub_f3(middle, top));
        const float lower_len = purr_length_f3(purr_sub_f3(end, middle));
        purr_float3 bent_end = end;
        if (upper_len > 0.000001f && lower_len > 0.000001f) {
            const float reach = purr_clamp_f(purr_length_f3(purr_sub_f3(target, top)), purr_abs_f(upper_len - lower_len), upper_len + lower_len);
            const purr_float3 u = purr_div_f3(purr_sub_f3(middle, top), purr_f3_splat(upper_len));
            const purr_float3 v = purr_div_f3(purr_sub_f3(end, middle), purr_f3_splat(lower_len));
            purr_float3 side = purr_normalize_f3(purr_sub_f3(v, purr_mul_f3(u, purr_f3_splat(purr_dot_f3(u, v)))));
            if (purr_dot_f3(side, side) == 0.0f) {
                side = purr_normalize_f3(purr_sub_f3(purr_mul_f3(u, purr_f3_splat(purr_dot_f3(u, limb.bend))), limb.bend));
                if (purr_dot_f3(side, side) == 0.0f)
                    side = purr_normalize_f3(purr_cross_f3(u, purr_abs_f(u.x) < 0.9f ? (purr_float3){1.0f, 0.0f, 0.0f} : (purr_float3){0.0f, 1.0f, 0.0f}));
            }
            const float cosine = purr_clamp_f((((reach * reach) - (upper_len * upper_len)) - (lower_len * lower_len)) / ((2.0f * upper_len) * lower_len), -1.0f, 1.0f);
            const purr_float3 bent = purr_add_f3(purr_mul_f3(u, purr_f3_splat(cosine)),
                purr_mul_f3(side, purr_f3_splat(purr_sqrt_f(purr_max_f(1.0f - (cosine * cosine), 0.0f)))));
            bend = purr_fromto_q(v, bent);
            bent_end = purr_add_f3(middle, purr_rotate_q(bend, purr_sub_f3(end, middle)));
        }
        const purr_float3 to = purr_sub_f3(target, top);
        swing = purr_fromto_q(purr_sub_f3(bent_end, top), to);
        const float hw = purr_saturate_f(g.hint_weight);
        if (hw > 0.0f && purr_dot_f3(to, to) > 0.0f) {
            const purr_float3 axis = purr_normalize_f3(to);
            const purr_float3 knee = purr_rotate_q(swing, purr_sub_f3(middle, top));
            const purr_float3 hint = purr_sub_f3(g.hint, top);
            const purr_float3 k = purr_sub_f3(knee, purr_mul_f3(axis, purr_f3_splat(purr_dot_f3(axis, knee))));
            const purr_float3 h = purr_sub_f3(hint, purr_mul_f3(axis, purr_f3_splat(purr_dot_f3(axis, hint))));
            if (purr_dot_f3(k, k) > 0.000000000001f && purr_dot_f3(h, h) > 0.000000000001f) {
                const float angle = purr_atan2_f(purr_dot_f3(axis, purr_cross_f3(k, h)), purr_dot_f3(k, h));
                swing = purr_mul_q(purr_axisangle_q(axis, angle * hw), swing);
            }
        }
    }
    const purr_quaternion end_parent = parent_rot(limb.end);
    if (pw > 0.0f) {
        set_local_rot(limb.upper, parent_rot(limb.upper), purr_mul_q(swing, ws.model[limb.upper].rotation));
        set_local_rot(limb.lower, parent_rot(limb.lower), purr_mul_q(bend, ws.model[limb.lower].rotation));
    }
    if (rw > 0.0f) {
        const purr_quaternion turned = purr_mul_q(purr_mul_q(swing, bend), ws.model[limb.end].rotation);
        const purr_quaternion goal = purr_normalize_q(g.rotation);
        set_local_rot(limb.end, purr_mul_q(purr_mul_q(swing, bend), end_parent), rw >= 1.0f ? goal : purr_slerp_q(turned, goal, rw));
    }
    const int32_t root = pw > 0.0f ? limb.upper : limb.end;
    if (any_goal_under(root, goals, next_goal, goal_count)) invalidate_model();
}

void animator_pose_solve_ik(const ik_goal *goals, const int32_t goal_count, const look_at *look,
    const int32_t *human, const int32_t human_count, const purr_float3 forward)
{
    ws.forward = forward;
    const int32_t count = ws.count;
    if (count <= 0) return;
    ensure_pose_ready();
    memset(ws.model_gen, 0, (size_t)count * sizeof(uint32_t));
    ws.gen = 1u;
    if (look && purr_saturate_f(look->weight) > 0.0f) solve_look_in_ws(*look, human, human_count, goals, goal_count);
    for (int32_t i = 0; goals && i < goal_count; i++) {
        if (purr_saturate_f(goals[i].position_weight) > 0.0f || purr_saturate_f(goals[i].rotation_weight) > 0.0f)
            solve_goal_in_ws(goals[i], human, human_count, goals, i + 1, goal_count);
    }
}

void animator_solve_ik_list(const bone_rest *bones, const int32_t bone_count, const ik_goal *goals, const int32_t goal_count,
    const look_at *look, const int32_t *human, const int32_t human_count, const purr_float3 forward, const bone_pose *in_local,
    const int32_t local_count, purr_list_out *out_local)
{
    if (!bones || !in_local || bone_count <= 0 || local_count != bone_count) {
        if (in_local && local_count > 0) {
            void *room = purr_list_out_room(out_local, (uint32_t)local_count);
            if (room) memcpy(room, in_local, (size_t)local_count * sizeof(bone_pose));
            purr_list_out_count(out_local, room ? (uint32_t)local_count : 0);
        } else {
            purr_list_out_count(out_local, 0);
        }
        return;
    }
    ws_ensure(bone_count);
    ws.count = bone_count;
    ws.pose_ready = true;
    memcpy(ws.bones, bones, (size_t)bone_count * sizeof(bone_rest));
    memcpy(ws.pose, in_local, (size_t)bone_count * sizeof(bone_pose));
    animator_pose_solve_ik(goals, goal_count, look, human, human_count, forward);
    animator_pose_finish(out_local);
}

// ---------------------------------------------------------------------------
// Rollback-safe, thread-local pose cache for repeated ModelPose / LocalPose
// queries with active IK. Keyed by the exact bit-level inputs that determine
// the pose (never by tick number or entity address), so rollbacks, snapshot
// restores, second worlds, and mid-tick parameter or IK mutations automatically
// miss and recompute. Results are bit-identical to uncached Poses / ModelPoseOf.

enum { POSE_CACHE_SLOTS = 16, KEY_INLINE = 1024 };

typedef struct layer_key {
    int32_t state;
    float time;
    int32_t pacer;
    int32_t next;
    float next_time;
    int32_t next_pacer;
    float elapsed;
    float duration;
    int32_t transition;
    uint32_t held;
    int32_t held_from;
    float held_from_time;
    int32_t held_to;
    float held_to_time;
    float held_weight;
} layer_key;
_Static_assert(sizeof(layer_key) == 60, "layer_key must have no padding");

typedef struct under_key {
    int32_t layer;
    int32_t state;
    float time;
    int32_t pacer;
    int32_t transition;
    float elapsed;
    float duration;
} under_key;
_Static_assert(sizeof(under_key) == 28, "under_key must have no padding");

typedef struct pose_cache_slot {
    uint64_t hash;
    uint32_t key_len;
    uint32_t key_room;
    uint32_t lru;
    int32_t bone_count;
    int32_t room;
    uint32_t model_gen;
    uint8_t *key;
    int32_t *parent;
    bone_pose *local;
    bone_pose *model;
    uint32_t *model_valid;
    void *heap;
} pose_cache_slot;

typedef struct pose_cache {
    pose_cache_slot slots[POSE_CACHE_SLOTS];
    uint32_t clock;
    int32_t last_slot;
    uint64_t pending_hash;
    uint32_t pending_len;
    uint8_t *key_buf;
    uint32_t key_room;
    uint8_t in_key[KEY_INLINE];
    void *key_heap;
} pose_cache;

static PURR_THREAD_LOCAL pose_cache pc;

static uint8_t *pc_key_room(const uint32_t need)
{
    if (need <= KEY_INLINE) {
        pc.key_buf = pc.in_key;
        return pc.key_buf;
    }
    if (need > pc.key_room) {
        uint32_t next = pc.key_room ? pc.key_room * 2u : 2048u;
        while (next < need) next *= 2u;
        free(pc.key_heap);
        pc.key_heap = purr_alloc(next);
        pc.key_room = next;
    }
    pc.key_buf = (uint8_t *)pc.key_heap;
    return pc.key_buf;
}

static void pc_slot_ensure(pose_cache_slot *s, const uint32_t key_len, const int32_t bone_count)
{
    if (key_len > s->key_room) {
        uint32_t next = s->key_room ? s->key_room * 2u : 512u;
        while (next < key_len) next *= 2u;
        free(s->key);
        s->key = (uint8_t *)purr_alloc(next);
        s->key_room = next;
    }
    if (bone_count > s->room) {
        int32_t next = s->room ? s->room * 2 : 64;
        while (next < bone_count) next *= 2;
        const size_t n = (size_t)next;
        const size_t total = n * (sizeof(int32_t) + sizeof(bone_pose) * 2 + sizeof(uint32_t));
        free(s->heap);
        s->heap = purr_alloc(total);
        s->room = next;
        uint8_t *p = (uint8_t *)s->heap;
        s->local = (bone_pose *)(void *)p; p += n * sizeof(bone_pose);
        s->model = (bone_pose *)(void *)p; p += n * sizeof(bone_pose);
        s->parent = (int32_t *)(void *)p; p += n * sizeof(int32_t);
        s->model_valid = (uint32_t *)(void *)p;
        memset(s->model_valid, 0, n * sizeof(uint32_t));
        s->model_gen = 0u;
    }
}

static uint64_t hash_key(const uint8_t *p, const uint32_t len)
{
    uint64_t h = UINT64_C(0x9e3779b97f4a7c15) ^ len;
    uint32_t i = 0;
    for (; i + 8 <= len; i += 8) {
        uint64_t v;
        memcpy(&v, p + i, 8);
        h ^= v;
        h *= UINT64_C(0xbf58476d1ce4e5b9);
        h ^= h >> 31;
    }
    if (i < len) {
        uint64_t tail = 0;
        memcpy(&tail, p + i, len - i);
        h ^= tail;
        h *= UINT64_C(0xbf58476d1ce4e5b9);
        h ^= h >> 31;
    }
    return h;
}

static uint32_t pc_tick_clock(void)
{
    if (++pc.clock == 0u) {
        for (int i = 0; i < POSE_CACHE_SLOTS; i++) pc.slots[i].lru = 0u;
        pc.clock = 1u;
    }
    return pc.clock;
}

// All that decides a pose, side by side in pc.key_buf: how many bytes
static uint32_t pose_key(const int32_t controller, const float *values, const int32_t value_count,
    const float *weights, const int32_t weight_count, const layer_play *layers, const int32_t layer_count,
    const under_play *under, const int32_t under_count, const ik_goal *goals, const int32_t goal_count, const look_at *look,
    const bone_set *sets, const int32_t set_count)
{
    const int32_t vc = values && value_count > 0 ? value_count : 0;
    const int32_t wc = weights && weight_count > 0 ? weight_count : 0;
    const int32_t lc = layers && layer_count > 0 ? layer_count : 0;
    const int32_t uc = under && under_count > 0 ? under_count : 0;
    const int32_t gc = goals && goal_count > 0 ? goal_count : 0;
    const int32_t sc = sets && set_count > 0 ? set_count : 0;
    const uint32_t total = (uint32_t)(7 * sizeof(int32_t) + sizeof(look_at)
        + (size_t)vc * sizeof(float) + (size_t)wc * sizeof(float)
        + (size_t)lc * sizeof(layer_key) + (size_t)uc * sizeof(under_key) + (size_t)gc * sizeof(ik_goal)
        + (size_t)sc * sizeof(bone_set));
    uint8_t *buf = pc_key_room(total);
    uint8_t *out = buf;
    const int32_t hdr[7] = {controller, vc, wc, lc, uc, gc, sc};
    memcpy(out, hdr, sizeof hdr); out += sizeof hdr;
    if (look) memcpy(out, look, sizeof(look_at));
    else memset(out, 0, sizeof(look_at));
    out += sizeof(look_at);
    if (vc) { memcpy(out, values, (size_t)vc * sizeof(float)); out += (size_t)vc * sizeof(float); }
    if (wc) { memcpy(out, weights, (size_t)wc * sizeof(float)); out += (size_t)wc * sizeof(float); }
    for (int32_t i = 0; i < lc; i++) {
        const layer_key lk = {
            layers[i].state, layers[i].time, layers[i].pacer, layers[i].next, layers[i].next_time, layers[i].next_pacer,
            layers[i].elapsed, layers[i].duration, layers[i].transition, layers[i].held ? 1u : 0u,
            layers[i].held_from, layers[i].held_from_time,
            layers[i].held_to, layers[i].held_to_time, layers[i].held_weight,
        };
        memcpy(out, &lk, sizeof lk);
        out += sizeof lk;
    }
    for (int32_t i = 0; i < uc; i++) {
        const under_key uk = {under[i].layer, under[i].refers ? -2 - under[i].state : under[i].state, under[i].time, under[i].pacer, under[i].transition, under[i].elapsed, under[i].duration};
        memcpy(out, &uk, sizeof uk);
        out += sizeof uk;
    }
    if (gc) { memcpy(out, goals, (size_t)gc * sizeof(ik_goal)); out += (size_t)gc * sizeof(ik_goal); }
    if (sc) memcpy(out, sets, (size_t)sc * sizeof(bone_set));
    return total;
}

bool animator_pose_cache_find(const int32_t controller, const float *values, const int32_t value_count,
    const float *weights, const int32_t weight_count, const layer_play *layers, const int32_t layer_count,
    const under_play *under, const int32_t under_count, const ik_goal *goals, const int32_t goal_count, const look_at *look,
    const bone_set *sets, const int32_t set_count)
{
    const uint32_t total = pose_key(controller, values, value_count, weights, weight_count, layers, layer_count, under, under_count,
                                    goals, goal_count, look, sets, set_count);
    const uint8_t *buf = pc.key_buf;
    const uint64_t hash = hash_key(buf, total);
    const int32_t last = pc.last_slot;
    if (last >= 0 && last < POSE_CACHE_SLOTS) {
        pose_cache_slot *s = &pc.slots[last];
        if (s->bone_count > 0 && s->hash == hash && s->key_len == total && memcmp(s->key, buf, total) == 0) {
            s->lru = pc_tick_clock();
            return true;
        }
    }
    for (int32_t i = 0; i < POSE_CACHE_SLOTS; i++) {
        if (i == last) continue;
        pose_cache_slot *s = &pc.slots[i];
        if (s->bone_count > 0 && s->hash == hash && s->key_len == total && memcmp(s->key, buf, total) == 0) {
            pc.last_slot = i;
            s->lru = pc_tick_clock();
            return true;
        }
    }
    pc.pending_hash = hash;
    pc.pending_len = total;
    return false;
}

void animator_pose_cache_store(void)
{
    const int32_t count = ws.count;
    if (count <= 0 || pc.pending_len == 0u) return;
    ensure_pose_ready();
    int32_t victim = 0;
    for (int32_t i = 0; i < POSE_CACHE_SLOTS; i++) {
        if (pc.slots[i].bone_count == 0) {
            victim = i;
            break;
        }
        if (pc.slots[i].lru < pc.slots[victim].lru) victim = i;
    }
    pose_cache_slot *s = &pc.slots[victim];
    pc_slot_ensure(s, pc.pending_len, count);
    memcpy(s->key, pc.key_buf, pc.pending_len);
    s->hash = pc.pending_hash;
    s->key_len = pc.pending_len;
    s->bone_count = count;
    memcpy(s->local, ws.pose, (size_t)count * sizeof(bone_pose));
    for (int32_t b = 0; b < count; b++) s->parent[b] = ws.bones[b].parent;
    if (++s->model_gen == 0u) {
        memset(s->model_valid, 0, (size_t)s->room * sizeof(uint32_t));
        s->model_gen = 1u;
    }
    s->lru = pc_tick_clock();
    pc.last_slot = victim;
}

bone_pose animator_pose_cache_local(const int32_t bone)
{
    const pose_cache_slot *s = &pc.slots[pc.last_slot];
    if (bone < 0 || bone >= s->bone_count) return still();
    return s->local[bone];
}

bone_pose animator_pose_cache_model(const int32_t bone)
{
    pose_cache_slot *s = &pc.slots[pc.last_slot];
    if (bone < 0 || bone >= s->bone_count) return still();
    if (s->model_valid[bone] == s->model_gen) return s->model[bone];
    // Bottom-up composition matching ModelPoseOf's exact floating-point order
    bone_pose pose = s->local[bone];
    int32_t parent = s->parent[bone];
    for (int32_t depth = 0; depth < 256 && parent >= 0 && parent < s->bone_count; depth++) {
        const bone_pose p = s->local[parent];
        pose.position = purr_add_f3(p.position, purr_rotate_q(p.rotation, purr_mul_f3(p.scale, pose.position)));
        pose.rotation = purr_mul_q(p.rotation, mirrored(p.scale, pose.rotation));
        pose.scale = purr_mul_f3(p.scale, pose.scale);
        parent = s->parent[parent];
    }
    s->model[bone] = pose;
    s->model_valid[bone] = s->model_gen;
    return pose;
}

// ---------------------------------------------------------------------------
// The poses this machine shows. One is worked out once, when its tick is first drawn, and kept while frames mix it with the
// one before or after. By the same bytes as the cache above, as their hash alone: a rollback's other pose has another
// number here, and characters that play the same share one.

enum { SHOWN_FIRST = 256, SHOWN_FRAMES = 8 }; // (A frame counts once for each world that's drawn)

typedef struct shown_pose {
    uint64_t key; // 0: none
    uint32_t frame; // The last that had it
    int32_t count; // Its bones, then the layers it's of
    int32_t controller;
    int32_t layer_count;
    bone_pose *bones;
    layer_play *layers;
    uint64_t given; // All that decides it but what its layers play, as a hash
} shown_pose;

typedef struct shown_poses {
    shown_pose *at; // Found from its key on, where the next free one ends the search
    uint32_t room;
    uint32_t used;
    uint32_t frame;
} shown_poses;

static PURR_THREAD_LOCAL shown_poses shown;

static shown_pose *shown_at(const uint64_t key)
{
    if (!shown.room) return NULL;
    uint32_t i = (uint32_t)(key >> 32) & (shown.room - 1u);
    while (shown.at[i].key && shown.at[i].key != key) i = (i + 1u) & (shown.room - 1u);
    return &shown.at[i];
}

// Room for one more: those that no frame had of late go first
static void shown_make_room(void)
{
    if (shown.used * 2u < shown.room) return;
    shown_pose *const old = shown.at;
    const uint32_t count = shown.room;
    uint32_t stay = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (!old[i].key) continue;
        if (shown.frame - old[i].frame <= SHOWN_FRAMES) stay++;
        else {
            free(old[i].bones);
            free(old[i].layers);
            old[i].key = 0u;
        }
    }
    shown.room = count ? count : SHOWN_FIRST;
    while (stay * 4u > shown.room) shown.room *= 2u;
    shown.at = (shown_pose *)purr_alloc_zeroed(shown.room, sizeof *shown.at);
    shown.used = stay;
    for (uint32_t i = 0; i < count; i++) {
        if (old[i].key) *shown_at(old[i].key) = old[i];
    }
    free(old);
}

int64_t animator_shown_key(const int32_t controller, const float *values, const int32_t value_count,
    const float *weights, const int32_t weight_count, const layer_play *layers, const int32_t layer_count,
    const under_play *under, const int32_t under_count, const ik_goal *goals, const int32_t goal_count, const look_at *look,
    const bone_set *sets, const int32_t set_count)
{
    const uint32_t total = pose_key(controller, values, value_count, weights, weight_count, layers, layer_count, under, under_count,
                                    goals, goal_count, look, sets, set_count);
    const uint64_t key = hash_key(pc.key_buf, total);
    return (int64_t)(key ? key : 1u);
}

void animator_shown_frame(void) { shown.frame++; }

bool animator_shown_has(const int64_t key)
{
    shown_pose *s = shown_at((uint64_t)key);
    if (!s || !s->key) return false;
    s->frame = shown.frame;
    return true;
}

// The hash of what pose_key wrote last, but for the layers
static uint64_t shown_given(void)
{
    int32_t hdr[7];
    if (!pc.key_buf) return 0u;
    memcpy(hdr, pc.key_buf, sizeof hdr);
    const uint32_t first = (uint32_t)(sizeof hdr + sizeof(look_at) + (size_t)(hdr[1] + hdr[2]) * sizeof(float));
    const uint32_t layers = (uint32_t)((size_t)hdr[3] * sizeof(layer_key) + (size_t)hdr[4] * sizeof(under_key));
    const uint32_t rest = (uint32_t)((size_t)hdr[5] * sizeof(ik_goal) + (size_t)hdr[6] * sizeof(bone_set));
    return hash_key(pc.key_buf, first) * 31u + hash_key(pc.key_buf + first + layers, rest);
}

static shown_pose *shown_new(const uint64_t key, const int32_t count, const int32_t controller, const layer_play *layers, const int32_t layer_count)
{
    shown_make_room();
    shown_pose *s = shown_at(key);
    if (s->key) return NULL;
    *s = (shown_pose){.key = key, .frame = shown.frame, .count = count, .controller = controller, .layer_count = layer_count};
    if (count) s->bones = (bone_pose *)purr_alloc((size_t)count * sizeof(bone_pose));
    if (layer_count > 0) {
        s->layers = (layer_play *)purr_alloc((size_t)layer_count * sizeof(layer_play));
        memcpy(s->layers, layers, (size_t)layer_count * sizeof(layer_play));
    }
    shown.used++;
    return s;
}

void animator_shown_keep(const int64_t key, const int32_t bones, const int32_t controller, const layer_play *layers, const int32_t layer_count)
{
    const int32_t count = bones > 0 && ws.count > 0 ? ws.count : 0;
    const uint64_t given = shown_given();
    if (count) ensure_pose_ready();
    shown_pose *s = shown_new((uint64_t)key, count, controller, layers, layer_count);
    if (!s) return;
    s->given = given;
    if (count) memcpy(s->bones, ws.pose, (size_t)count * sizeof(bone_pose));
}

// Whether a layer's time went on to `last`, straight or over `skipped` ticks like the one from there to `time`, by about
static int32_t went_on(const float was, const float last, const float time, const int32_t skipped)
{
    if (last == was) return 1;
    const float over = last - was, step = time - last;
    return skipped > 0 && skipped < 4 && over * step > 0.0f && over / step < 2.0f * (float)skipped ? 2 : 0;
}

// How every layer went on from what it played in that pose: 1 is straight, 2 over `skipped` ticks, and 0 not at all, where
// one was put to another state or time (Play), or took a transition that takes no time. What was played then may be under it now
int32_t animator_shown_leads(const int64_t key, const int32_t controller, const layer_play *layers, const int32_t layer_count,
    const under_play *under, const int32_t under_count, const int32_t skipped)
{
    const shown_pose *s = key ? shown_at((uint64_t)key) : NULL;
    if (!s || !s->key || s->controller != controller || s->layer_count != layer_count) return 0;
    int32_t how = 1;
    bool moves = false;
    for (int32_t i = 0; i < layer_count; i++) {
        const layer_play *was = &s->layers[i], *now = &layers[i];
        if (now->state == was->state && (now->state < 0 || (now->hidden && was->hidden))) continue;
        int32_t went = now->state == was->state ? went_on(was->time, now->last, now->time, skipped) : 0;
        if (!went && was->next >= 0 && now->state == was->next) went = went_on(was->next_time, now->last, now->time, skipped);
        if (!went && was->next >= 0 && now->next == was->next) went = went_on(was->next_time, now->next_last, now->next_time, skipped);
        for (int32_t k = 0; k < under_count && !went; k++) {
            if (under[k].layer != i || under[k].refers) continue;
            if (under[k].state == was->state) went = went_on(was->time, under[k].last, under[k].time, skipped);
            if (!went && was->next >= 0 && under[k].state == was->next) went = went_on(was->next_time, under[k].last, under[k].time, skipped);
        }
        if (!went) return 0;
        if (went == 2) how = 2;
        moves = moves || now->last != now->time;
    }
    return !moves && skipped > 0 ? 2 : how;
}

bool animator_shown_steady(const int64_t from, const int64_t to)
{
    const shown_pose *a = shown_at((uint64_t)from), *b = shown_at((uint64_t)to);
    if (!a || !b || !a->key || !b->key || a->given != b->given || a->layer_count != b->layer_count) return false;
    for (int32_t i = 0; i < a->layer_count; i++)
        if (a->layers[i].state != b->layers[i].state) return false; // (A blend that began is known a step back, one that's through isn't)
    return true;
}

static void mix_bones(bone_pose *room, const bone_pose *a, const bone_pose *b, const int32_t count, const float t)
{
    memcpy(room, b, (size_t)count * sizeof(bone_pose));
    for (int32_t i = 0; i < count; i++) {
        const bone_pose *p = &a[i], *q = &b[i];
        if (memcmp(p, q, sizeof *p) == 0) continue;
        room[i].position = lerp3(&p->position.x, &q->position.x, t);
        room[i].rotation = nlerp(&p->rotation.value.x, &q->rotation.value.x, t);
        room[i].scale = lerp3(&p->scale.x, &q->scale.x, t);
    }
}

// A pose of its own `t` of the way from one to the other, with the later's layers as they were before its tick
int64_t animator_shown_between(const int64_t from, const int64_t to, const float t)
{
    const struct { int64_t from, to; float t, none; } of = {from, to, t, 0.0f};
    const uint64_t hash = hash_key((const uint8_t *)&of, sizeof of), key = hash ? hash : 1u;
    if (animator_shown_has((int64_t)key)) return (int64_t)key;
    const shown_pose *b = shown_at((uint64_t)to);
    shown_pose *s = shown_new(key, b->count, b->controller, b->layers, b->layer_count);
    if (!s) return to;
    const shown_pose *a = shown_at((uint64_t)from);
    b = shown_at((uint64_t)to);
    for (int32_t i = 0; i < s->layer_count; i++) {
        s->layers[i].time = s->layers[i].last;
        s->layers[i].next_time = s->layers[i].next_last;
    }
    if (s->count) mix_bones(s->bones, a->count == s->count ? a->bones : b->bones, b->bones, s->count, t);
    return (int64_t)key;
}

// `t` of the way from one to the other. A bone that's the same in both is those very bits, so that nothing is written for it
void animator_shown_mix(const int64_t from, const int64_t to, const float t, purr_list_out *out)
{
    const shown_pose *b = shown_at((uint64_t)to), *a = from == to ? b : shown_at((uint64_t)from);
    const int32_t count = b && b->key ? b->count : 0;
    bone_pose *room = count ? (bone_pose *)purr_list_out_room(out, (uint32_t)count) : NULL;
    purr_list_out_count(out, room ? (uint32_t)count : 0u);
    if (!room) return;
    if (a == b || !a || a->count != count) memcpy(room, b->bones, (size_t)count * sizeof(bone_pose));
    else mix_bones(room, a->bones, b->bones, count, t);
}
