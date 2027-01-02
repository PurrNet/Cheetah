// Doll.prefab, of bodies joined to the prefab's own root, as a player's ragdoll is, and Shelf.unity, a scene with one: Doll's
// root has a body, and a fixed joint to its Head; its Torso is on a hinge to the root, and its Arm, under the Torso, on one
// to the Torso and a second to the root. Each is a kilogram, a meter under what it's under.

#ifndef PURR_TESTS_UNITY_DOLL_H
#define PURR_TESTS_UNITY_DOLL_H

#include <stdio.h>
#include <string.h>

// The components of the doll's bodies and joints, 2D's or 3D's (unity_twin_yaml.h), and a joint's field of its connected body
typedef struct {
    const char *body, *hinge, *fixed, *connected;
} unity_doll;

static void doll_add(char *text, const size_t size, const char *more)
{
    const size_t n = strlen(text);
    snprintf(text + n, size - n, "%s", more);
}

// An object of the doll: its documents are `id`0 (the object), 1 (its Transform), 2 (its body) and 3 on (its joints, each to
// the body of the object `to`)
static void doll_object(const unity_doll *d, char *text, const size_t size, const int id, const char *name, const int father,
                        const char *children, const char *const joints[], const int to[], const int count)
{
    char part[1024];
    snprintf(part, sizeof part, "--- !u!1 &%d0\nGameObject:\n  m_Component:\n  - component: {fileID: %d1}\n  - component: {fileID: %d2}\n",
             id, id, id);
    doll_add(text, size, part);
    for (int i = 0; i < count; i++) {
        snprintf(part, sizeof part, "  - component: {fileID: %d%d}\n", id, 3 + i);
        doll_add(text, size, part);
    }
    snprintf(part, sizeof part, "  m_Name: %s\n  m_IsActive: 1\n"
             "--- !u!4 &%d1\nTransform:\n  m_GameObject: {fileID: %d0}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
             "  m_LocalPosition: {x: 0, y: %d, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:%s\n  m_Father: {fileID: %d%s}\n"
             "--- !u!114 &%d2\n%s  m_GameObject: {fileID: %d0}\n  m_Simulated: 1\n  m_Mass: 1\n",
             name, id, id, father ? -1 : 0, children, father, father ? "1" : "", id, d->body, id);
    doll_add(text, size, part);
    for (int i = 0; i < count; i++) {
        snprintf(part, sizeof part, "--- !u!114 &%d%d\n%s  m_GameObject: {fileID: %d0}\n  m_Enabled: 1\n  %s: {fileID: %d2}\n"
                 "  m_AutoConfigureConnectedAnchor: 1\n  m_Anchor: {x: 0, y: 0, z: 0}\n  m_Axis: {x: 0, y: 0, z: 1}\n",
                 id, 3 + i, joints[i], id, d->connected, to[i]);
        doll_add(text, size, part);
    }
}

#define DOLL_GUID "7e570000000000000000000000000d01"
#define DOLL_META "fileFormatVersion: 2\nguid: " DOLL_GUID "\n"
#define DOLL_SCENE_META "fileFormatVersion: 2\nguid: 7e570000000000000000000000000d02\n"

static const char *doll_prefab(const unity_doll *d)
{
    static char text[8192];
    strcpy(text, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n");
    doll_object(d, text, sizeof text, 1, "Doll", 0, "\n  - {fileID: 21}\n  - {fileID: 31}", (const char *const[]){d->fixed}, (const int[]){2}, 1);
    doll_object(d, text, sizeof text, 2, "Head", 1, " []", NULL, NULL, 0);
    doll_object(d, text, sizeof text, 3, "Torso", 1, "\n  - {fileID: 41}", (const char *const[]){d->hinge}, (const int[]){1}, 1);
    doll_object(d, text, sizeof text, 4, "Arm", 3, " []", (const char *const[]){d->hinge, d->hinge}, (const int[]){3, 1}, 2);
    return text;
}

static const char doll_scene[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
    "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
    "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " DOLL_GUID ", type: 3}\n"
    "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n";

#endif
