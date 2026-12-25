#pragma once

#include "purr/skinned.h"

// Humanoid roles follow Unity's HumanBodyBones order. A rig maps each role
// to a node of its reference pose. Missing roles have node index -1.
typedef enum purr_humanoid_bone {
    PURR_HUMANOID_HIPS,
    PURR_HUMANOID_LEFT_UPPER_LEG, PURR_HUMANOID_RIGHT_UPPER_LEG,
    PURR_HUMANOID_LEFT_LOWER_LEG, PURR_HUMANOID_RIGHT_LOWER_LEG,
    PURR_HUMANOID_LEFT_FOOT, PURR_HUMANOID_RIGHT_FOOT,
    PURR_HUMANOID_SPINE, PURR_HUMANOID_CHEST, PURR_HUMANOID_NECK, PURR_HUMANOID_HEAD,
    PURR_HUMANOID_LEFT_SHOULDER, PURR_HUMANOID_RIGHT_SHOULDER,
    PURR_HUMANOID_LEFT_UPPER_ARM, PURR_HUMANOID_RIGHT_UPPER_ARM,
    PURR_HUMANOID_LEFT_LOWER_ARM, PURR_HUMANOID_RIGHT_LOWER_ARM,
    PURR_HUMANOID_LEFT_HAND, PURR_HUMANOID_RIGHT_HAND,
    PURR_HUMANOID_LEFT_TOES, PURR_HUMANOID_RIGHT_TOES,
    PURR_HUMANOID_LEFT_EYE, PURR_HUMANOID_RIGHT_EYE, PURR_HUMANOID_JAW,
    PURR_HUMANOID_LEFT_THUMB_PROXIMAL, PURR_HUMANOID_LEFT_THUMB_INTERMEDIATE, PURR_HUMANOID_LEFT_THUMB_DISTAL,
    PURR_HUMANOID_LEFT_INDEX_PROXIMAL, PURR_HUMANOID_LEFT_INDEX_INTERMEDIATE, PURR_HUMANOID_LEFT_INDEX_DISTAL,
    PURR_HUMANOID_LEFT_MIDDLE_PROXIMAL, PURR_HUMANOID_LEFT_MIDDLE_INTERMEDIATE, PURR_HUMANOID_LEFT_MIDDLE_DISTAL,
    PURR_HUMANOID_LEFT_RING_PROXIMAL, PURR_HUMANOID_LEFT_RING_INTERMEDIATE, PURR_HUMANOID_LEFT_RING_DISTAL,
    PURR_HUMANOID_LEFT_LITTLE_PROXIMAL, PURR_HUMANOID_LEFT_LITTLE_INTERMEDIATE, PURR_HUMANOID_LEFT_LITTLE_DISTAL,
    PURR_HUMANOID_RIGHT_THUMB_PROXIMAL, PURR_HUMANOID_RIGHT_THUMB_INTERMEDIATE, PURR_HUMANOID_RIGHT_THUMB_DISTAL,
    PURR_HUMANOID_RIGHT_INDEX_PROXIMAL, PURR_HUMANOID_RIGHT_INDEX_INTERMEDIATE, PURR_HUMANOID_RIGHT_INDEX_DISTAL,
    PURR_HUMANOID_RIGHT_MIDDLE_PROXIMAL, PURR_HUMANOID_RIGHT_MIDDLE_INTERMEDIATE, PURR_HUMANOID_RIGHT_MIDDLE_DISTAL,
    PURR_HUMANOID_RIGHT_RING_PROXIMAL, PURR_HUMANOID_RIGHT_RING_INTERMEDIATE, PURR_HUMANOID_RIGHT_RING_DISTAL,
    PURR_HUMANOID_RIGHT_LITTLE_PROXIMAL, PURR_HUMANOID_RIGHT_LITTLE_INTERMEDIATE, PURR_HUMANOID_RIGHT_LITTLE_DISTAL,
    PURR_HUMANOID_UPPER_CHEST,
    PURR_HUMANOID_COUNT
} purr_humanoid_bone;

enum {
    PURR_HUMANOID_MISSING, PURR_HUMANOID_AUTOMATIC,
    PURR_HUMANOID_UNCERTAIN, PURR_HUMANOID_MANUAL
};

typedef enum purr_retarget_error {
    PURR_RETARGET_OK, PURR_RETARGET_INVALID_RIG, PURR_RETARGET_MISSING_BONE,
    PURR_RETARGET_AMBIGUOUS_BONE, PURR_RETARGET_INVALID_REFERENCE_POSE,
    PURR_RETARGET_INCOMPATIBLE_SKELETON, PURR_RETARGET_UNSUPPORTED_SCALE
} purr_retarget_error;

// Discovery may be partial. Both lists have PURR_HUMANOID_COUNT int32 values.
// A valid reference uses finite transforms and positive uniform local scale.
// Invalid data leaves the output lists unchanged. No pointer escapes the call.
bool purr_humanoid_auto(purr_list data, purr_list reference,
                        purr_list *bones, purr_list *status, uint32_t where);

// Prepare once for the actual animation export, separately from its rig's
// calibrated reference pose. The plan is immutable, pointer-free owned bytes.
// Outputs change only on success. root_scale receives the target/source leg
// length ratio. Required roles are hips, head, upper/lower arms and legs,
// hands and feet; torso, shoulder, neck, toes and fingers are optional.
int32_t purr_retarget_create(purr_list source_data,
                             purr_list source_reference_data, purr_list source_reference,
                             purr_list source_bones, purr_list source_status,
                             purr_list target_data, purr_list target_reference,
                             purr_list target_bones, purr_list target_status,
                             purr_list *plan, float *root_scale, uint32_t where);

// Transfer into the target skeleton, preserving its calibrated local lengths
// and scale. root_scale is absolute (zero removes root travel); root_offset is
// model-space metres; heading_degrees turns the result about the target up
// direction at its reference hips. Source scale animation is unsupported.
// Invalid inputs leave out unchanged. Source transforms and output may alias;
// output may not alias any byte list (plan or skeleton data).
bool purr_retarget_apply(purr_list plan, purr_list source_data, purr_list source_transforms,
                         purr_list target_data, float root_scale, purr_float3 root_offset,
                         float heading_degrees, float spine_distribution, float twist_distribution,
                         purr_list *out, uint32_t where);
