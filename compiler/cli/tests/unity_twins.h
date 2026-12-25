// A Unity scene's or prefab's text with the package's own bodies and joints (PurrRigidbody, PurrHingeJoint,
// PurrRigidbody2D...: unity_assets.h) made Unity's own of their names, with the fields they saved, which Unity's save
// under the same names. Unity's own are Unity's physics', and the match has none of them, which the tests that include
// this hold (unity_own_physics_test.c, unity_own_physics2d_test.c).

#ifndef PURR_TESTS_UNITY_TWINS_H
#define PURR_TESTS_UNITY_TWINS_H

#include "unity_assets.h"
#include "unity_twin_yaml.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The text with each of the package's bodies and joints made Unity's own of its name ("--- !u!114 &7\nMonoBehaviour:\n
// m_Script: {...}\n" as "--- !u!999 &7\nHingeJoint:\n"; the bake reads a document's kind by its name), the caller's to
// free. `made`, where given, is how many documents were changed
static char *unity_as_unitys(const char *text, int *made)
{
    static const struct {
        const char *key, *yaml;
    } twins[] = {
        {"Rigidbody", PURR_RIGIDBODY_YAML},
        {"WheelCollider", PURR_WHEEL_COLLIDER_YAML},
        {"HingeJoint", PURR_HINGE_JOINT_YAML},
        {"FixedJoint", PURR_FIXED_JOINT_YAML},
        {"SpringJoint", PURR_SPRING_JOINT_YAML},
        {"CharacterJoint", PURR_CHARACTER_JOINT_YAML},
        {"ConfigurableJoint", PURR_CONFIGURABLE_JOINT_YAML},
        {"Rigidbody2D", PURR_RIGIDBODY_2D_YAML},
        {"HingeJoint2D", PURR_HINGE_JOINT_2D_YAML},
        {"FixedJoint2D", PURR_FIXED_JOINT_2D_YAML},
        {"DistanceJoint2D", PURR_DISTANCE_JOINT_2D_YAML},
        {"SpringJoint2D", PURR_SPRING_JOINT_2D_YAML},
        {"SliderJoint2D", PURR_SLIDER_JOINT_2D_YAML},
        {"WheelJoint2D", PURR_WHEEL_JOINT_2D_YAML},
        {"FrictionJoint2D", PURR_FRICTION_JOINT_2D_YAML},
    };
    static const char header[] = "--- !u!";
    const size_t capacity = strlen(text) + 1;
    char *out = malloc(capacity);
    size_t n = 0;
    int count = 0;
    for (const char *line = text; *line;) {
        const char *end = strchr(line, '\n');
        end = end ? end + 1 : line + strlen(line);
        const char *id = strncmp(line, header, sizeof header - 1) == 0 ? memchr(line, '&', (size_t)(end - line)) : NULL;
        const char *key = NULL;
        size_t yaml = 0;
        for (size_t i = 0; id && !key && i < sizeof twins / sizeof twins[0]; i++) {
            yaml = strlen(twins[i].yaml);
            if (strncmp(end, twins[i].yaml, yaml) == 0) key = twins[i].key;
        }
        if (!key) {
            memcpy(out + n, line, (size_t)(end - line));
            n += (size_t)(end - line);
            line = end;
            continue;
        }
        const int written = snprintf(out + n, capacity - n, "--- !u!999 %.*s%s:\n", (int)(end - id), id, key);
        if (written < 0 || (size_t)written >= capacity - n) abort();
        n += (size_t)written;
        line = end + yaml;
        count++;
    }
    out[n] = '\0';
    if (made) *made = count;
    return out;
}

#endif
