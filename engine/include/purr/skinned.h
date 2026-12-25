#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/list.h"
#include "purr/math.h"
#include "purr/text.h"

// A skeleton node's parent-local transform. Pose values own a List of these;
// model bytes are immutable and use the portable layout in skinned_data.h.
typedef struct purr_bone_transform {
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 scale;
} purr_bone_transform;

// Own a copied model-data value in the destination heap. Canonical models
// become immutable, content-addressed assets, so stored decoded/baked clips
// share the ordinary sampling caches. Every owned copy gets its own lease;
// the borrowed source is not released. Scratch destinations and noncanonical
// bytes retain ordinary byte-list ownership. Release with purr_list_release.
void purr_skinned_own(purr_list *data, uint32_t where);

// Invalid model data has no nodes, clips or fingerprint. Names and matrices
// return empty text and identity; a failed lookup returns -1.
bool purr_skinned_valid(purr_list data);
uint64_t purr_skinned_fingerprint(purr_list data);
bool purr_skinned_compatible(purr_list a, purr_list b);
int32_t purr_skinned_bone_count(purr_list data);
int32_t purr_skinned_animation_count(purr_list data);
int32_t purr_skinned_find_bone(purr_list data, purr_str name);
int32_t purr_skinned_find_animation(purr_list data, purr_str name);
purr_str purr_skinned_bone_name(purr_list data, int32_t bone);
purr_str purr_skinned_animation_name(purr_list data, int32_t animation);
float purr_skinned_animation_duration(purr_list data, int32_t animation);

// Blend shapes, in the model's order: exact source names (empty for an
// unnamed one, which no lookup finds) and the file's default weights, which
// the model's vertices already have. Invalid data has none.
int32_t purr_skinned_shape_count(purr_list data);
int32_t purr_skinned_find_shape(purr_list data, purr_str name);
purr_str purr_skinned_shape_name(purr_list data, int32_t shape);
float purr_skinned_shape_weight(purr_list data, int32_t shape);

// The model's typed vertices with blend shape weights applied: `weights[i]` is
// shape i's weight; a missing or non-finite one is the shape's default. Each
// shape whose weight differs from its default adds (weight - default) * delta
// to the float3 at position_at, normal_at and tangent_at (-1: the vertex has
// none) of each vertex it moves, in shape order with plain float operations;
// an addition that would leave float range leaves that number as it was.
// Other bytes are copied. The result is a copy in the scratch area, or
// `vertices` itself when nothing moves, the data is invalid, or the counts or
// field places don't fit the model.
purr_list purr_skinned_shaped(purr_list data, purr_list weights, purr_list vertices, uint32_t vertex_size,
                              int32_t position_at, int32_t normal_at, int32_t tangent_at);

// Fill an owned pose list, reusing its storage. Each sample begins with the
// authored rest transforms, so absent channels never carry an earlier clip.
// Seconds are clamped to the clip's endpoints; callers choose looping before
// sampling. Invalid data or a clip outside the model leaves the list alone.
bool purr_skinned_rest(purr_list data, purr_list *transforms, uint32_t where);
bool purr_skinned_sample(purr_list data, int32_t animation, float seconds,
                         purr_list *transforms, uint32_t where);

// Bind a clip or an existing pose to another export of the same rig. Required
// nodes match unique exact names and parents, independently of source node
// order or authored default poses. Required source local transforms are copied
// directly; unrelated target nodes start at target rest. No retargeting is done.
// Sampling binds the selected clip's targets and ancestors; a pose, all its
// model's clip targets, changed transforms and ancestors. A required node with
// no node of its name in the target is skipped, with its channels. A node both
// have must have its parent bound to the target node's parent: one below a
// skipped node is refused. Ambiguous names, unnamed required nodes, different
// parents, or nothing bound at all fail and leave the destination untouched.
// These are bindings, not retargeting. Source and destination may alias.
// An unnamed identity wrapper directly under node zero is transparent only
// while its source clip channels and pose remain at rest; node zero is kept.
// A named top-level node with no node of its name on the other side (Blender's
// armature object) is folded into its bound children's local transforms; its
// scale must be uniform. A failed binding prints its reason once per pair.
bool purr_skinned_sample_into(purr_list target_data, purr_list animation_data, int32_t animation,
                              float seconds, purr_list *transforms, uint32_t where);
bool purr_skinned_pose_into(purr_list target_data, purr_list source_data, purr_list source_transforms,
                            purr_list *transforms, uint32_t where);

// Blend parent-local TRS values, with shortest-path quaternion interpolation.
// Callers check skeleton compatibility; unequal list counts leave out alone.
// Inputs and output may alias. Weight is clamped to 0..1, with NaN giving 0.
bool purr_skinned_blend(purr_list a, purr_list b, float weight,
                        purr_list *out, uint32_t where);

// Accumulated model-space transform, without inverse-bind offsets, and the
// complete palette of model-space skin matrices in the scratch area. Pose
// counts must match the model's nodes. Nothing caches a mutable pose's values.
purr_float4x4 purr_skinned_model(purr_list data, purr_list transforms, int32_t bone);
// Every node's model matrix, by node, in one pass from the root: each the
// bits purr_skinned_model gives for it. An empty list for a pose of another
// count or a model that can't be read. The list is made in `where`.
purr_list purr_skinned_models(purr_list data, purr_list transforms, uint32_t where);
purr_list purr_skinned_palette(purr_list data, purr_list transforms);
