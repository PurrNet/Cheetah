#pragma once

#include <stdint.h>

// An object of the program a game runs inside (Unity's mesh, material or sound, which Purr's UnityEngine.Mesh,
// UnityEngine.Material and UnityEngine.AudioClip are): the number that program knows it by, from 1, and nothing
// else. Nothing here reads one: a game holds it, and hands it back to that program. 0 is none.
typedef struct purr_external_ref {
    uint64_t id;
} purr_external_ref;
