// What the simulation takes of an object, for the editor's hint (unity_hints.inc): `purr unity --kinds`'s answer of
// each kind of Unity's components, and the build's record of each object (unity_sources.objects), each held to what
// the bake writes, both ways.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"
#include "unity_twin_yaml.h"

// The answer of one kind, its fields by name; the parsed text is json_release's
static const json *answer_of(const char *type, char **text)
{
    *text = unity_kinds(type);
    const json *root = json_parse(*text, strlen(*text));
    const json *kinds = json_get(root, "kinds");
    return kinds && kinds->kind == JSON_ARRAY && kinds->count == 1 ? kinds->items[0] : NULL;
}

static const char *field(const json *answer, const char *key)
{
    const char *s = json_str(json_get(answer, key));
    return s ? s : "";
}

static bool truth(const json *answer, const char *key)
{
    const json *v = json_get(answer, key);
    return v && v->kind == JSON_TRUE;
}

// Why an object with one of these is the match's: what walks the NavMeshes, what's in its way and what it goes over, a Tilemap and
// its Grid, which no UnityOnlyPhysics keeps Unity's. NULL for any other kind
static const char *unphysical(const char *kind)
{
    return strcmp(kind, "PurrNavMeshAgent") == 0 ? "agent" : strcmp(kind, "NavMeshObstacle") == 0 ? "obstacle"
        : strcmp(kind, "NavMeshLink") == 0 || strcmp(kind, "OffMeshLink") == 0 ? "link"
        : strcmp(kind, "Tilemap") == 0 || strcmp(kind, "Grid") == 0 ? "tilemap" : NULL;
}

// Every kind the bake reads has an answer that says what it does with one: simulated, with what it becomes, or left
// out, with why; and the package's UnityOnlyPhysics keeps what is under it Unity's. Seen failing with a kind left out of
// hints_becomes ("unknown").
PURR_TEST(unity_kinds_answer_every_kind_the_bake_reads)
{
    const char *names[128];
    const int count = unity_kinds_known(names, 128);
    PURR_REQUIRE(count > 30 && count <= 128);
    for (int i = 0; i < count; i++) {
        char *text;
        const json *a = answer_of(names[i], &text);
        PURR_REQUIRE(a != NULL);
        const char *word = field(a, "word");
        // (Unity's own Rigidbody and Rigidbody2D keep their object's physics Unity's, as UnityOnlyPhysics does)
        const bool keeps = strcmp(names[i], "UnityOnlyPhysics") == 0 || strcmp(names[i], "Rigidbody") == 0 || strcmp(names[i], "Rigidbody2D") == 0;
        const bool ok = keeps
                            ? strcmp(word, "unity") == 0 && truth(a, "keeps") && field(a, "becomes")[0]
                            : (strcmp(word, "simulated") == 0 && field(a, "becomes")[0] && !field(a, "why")[0])
                                  || (strcmp(word, "left") == 0 && field(a, "why")[0] && !field(a, "becomes")[0]);
        // Physics, which a UnityOnlyPhysics keeps Unity's, is every kind of physics_kind_of's but the package's own
        const bool physics = !keeps && strcmp(names[i], "PurrEntity") != 0 && !unphysical(names[i])
                             && strcmp(names[i], "Transform") != 0 && strcmp(names[i], "RectTransform") != 0;
        if (!ok || !truth(a, "read") || truth(a, "physics") != physics) printf("    %s: %s", names[i], text);
        PURR_CHECK(ok && truth(a, "read") && truth(a, "physics") == physics);
        json_release();
        free(text);
    }
    // ...and what it doesn't read is Unity's, with nothing more to say
    static const char *const unitys[] = {"MeshRenderer", "Animation", "AudioSource", "Light", "ParticleSystem"};
    for (size_t i = 0; i < sizeof unitys / sizeof unitys[0]; i++) {
        char *text;
        const json *a = answer_of(unitys[i], &text);
        PURR_CHECK(a && strcmp(field(a, "word"), "unity") == 0 && !truth(a, "read") && !field(a, "becomes")[0] && !truth(a, "keeps")
                   && !truth(a, "physics"));
        json_release();
        free(text);
    }
    // A name a line, in order, blanks and a line's spaces left out
    char *several = unity_kinds("  Rigidbody \r\n\nMeshRenderer\n");
    const json *root = json_parse(several, strlen(several));
    const json *kinds = json_get(root, "kinds");
    PURR_CHECK(kinds && kinds->count == 2 && strcmp(field(kinds->items[0], "type"), "Rigidbody") == 0
               && strcmp(field(kinds->items[1], "type"), "MeshRenderer") == 0);
    json_release();
    free(several);
    char *none = unity_kinds("");
    PURR_CHECK(strcmp(none, "{\"version\": 1, \"kinds\": []}\n") == 0);
    free(none);
}

// The kinds the answer says are left out that the bake has no code for (a decision, not an accident) are none the bake reads: where the bake comes to read one, its words are the bake's and this fails.
PURR_TEST(unity_kinds_editorial_are_none_of_the_bakes)
{
    const char *names[16];
    const int count = unity_kinds_editorial(names, 16);
    PURR_REQUIRE(count >= 3 && count <= 16);
    for (int i = 0; i < count; i++) {
        char *text;
        const json *a = answer_of(names[i], &text);
        const bool ok = a && strcmp(field(a, "word"), "left") == 0 && !truth(a, "read") && truth(a, "entity")
                        && strncmp(field(a, "why"), strcmp(names[i], "Animator") == 0 ? "with " : "which ", 5) == 0;
        if (!ok) printf("    %s: %s", names[i], text);
        PURR_CHECK(ok);
        json_release();
        free(text);
    }
    char *text;
    const json *animator = answer_of("Animator", &text);
    PURR_CHECK(animator && strcmp(field(animator, "setting"), "m_ApplyRootMotion") == 0);
    json_release();
    free(text);
}

// ---------------------------------------------------------------------------
// The record, against the bake's own text

#define KINDS_SCRATCH PURR_UNITY_SCRATCH "_hints"

// A root GameObject of the scene, `id` its number (its documents id00, id01, ...)
#define OBJECT(id, name) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
// ...and one under another (`father` its Transform's number)
#define CHILD(id, name, father) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: " #father "}\n"
// A component of it: its kind, its number among the object's (2 on), and its values
#define COMPONENT(id, n, kind, values) "--- !u!999 &" #id "0" #n "\n" kind ":\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" values
// ...and one of the package's own, a MonoBehaviour of its script (unity_twin_yaml.h)
#define TWIN(id, n, yaml, values) "--- !u!114 &" #id "0" #n "\n" yaml "  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" values
#define BODY(id) TWIN(id, 2, PURR_RIGIDBODY_YAML, "  m_Mass: 1\n  m_UseGravity: 1\n  m_IsKinematic: 0\n")
#define BOX(id) COMPONENT(id, 3, "BoxCollider", "  m_IsTrigger: 0\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n")
#define BODY2D(id) TWIN(id, 2, PURR_RIGIDBODY_2D_YAML, "  m_BodyType: 0\n  m_Mass: 1\n  m_GravityScale: 1\n  m_Simulated: 1\n")
#define BOX2D(id) COMPONENT(id, 3, "BoxCollider2D", "  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n")
#define JOINT(id, kind, yaml, values) OBJECT(id, kind) BODY(id) BOX(id) TWIN(id, 4, yaml, "  m_ConnectedBody: {fileID: 0}\n" values)
#define JOINT2D(id, kind, yaml, values) OBJECT(id, kind) BODY2D(id) BOX2D(id) TWIN(id, 4, yaml, "  m_ConnectedRigidBody: {fileID: 0}\n" values)
#define FREE "  m_XMotion: 2\n  m_YMotion: 2\n  m_ZMotion: 2\n  m_AngularXMotion: 2\n  m_AngularYMotion: 2\n  m_AngularZMotion: 2\n"

// An object for each kind the bake reads, by the kind's name (a joint with a body to be on), and what the bake writes
// of a kind it takes; a Rigidbody and a Rigidbody2D of Unity's own, each with a collider, which stay Unity's; and the
// package's own and the editorial kinds beside what the bake does make entities of
static const char *const kinds_scene[] = {
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n",
    OBJECT(10, "PurrRigidbody") BODY(10) BOX(10),
    OBJECT(70, "Rigidbody") COMPONENT(70, 2, "Rigidbody", "  m_Mass: 1\n  m_UseGravity: 1\n  m_IsKinematic: 0\n") BOX(70),
    OBJECT(71, "Rigidbody2D") COMPONENT(71, 2, "Rigidbody2D", "  m_BodyType: 0\n  m_Mass: 1\n  m_GravityScale: 1\n  m_Simulated: 1\n") BOX2D(71),
    OBJECT(11, "BoxCollider") BOX(11),
    OBJECT(12, "SphereCollider") COMPONENT(12, 2, "SphereCollider", "  m_IsTrigger: 0\n  m_Radius: 0.5\n  m_Center: {x: 0, y: 0, z: 0}\n"),
    OBJECT(13, "CapsuleCollider")
    COMPONENT(13, 2, "CapsuleCollider", "  m_IsTrigger: 0\n  m_Radius: 0.5\n  m_Height: 2\n  m_Direction: 1\n  m_Center: {x: 0, y: 0, z: 0}\n"),
    OBJECT(14, "MeshCollider") COMPONENT(14, 2, "MeshCollider", "  m_IsTrigger: 0\n  m_Convex: 0\n"
                                                                "  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"),
    OBJECT(26, "Meshless") COMPONENT(26, 2, "MeshCollider", "  m_IsTrigger: 0\n  m_Convex: 0\n  m_Mesh: {fileID: 0}\n"),
    OBJECT(15, "TerrainCollider")
    COMPONENT(15, 2, "TerrainCollider", "  m_TerrainData: {fileID: 15600000, guid: 4b1d5000000000000000000000000003, type: 2}\n"),
    OBJECT(27, "Terrainless") COMPONENT(27, 2, "TerrainCollider", "  m_TerrainData: {fileID: 0}\n"),
    OBJECT(16, "WheelCollider") BODY(16) BOX(16) COMPONENT(16, 4, "WheelCollider", "  m_Radius: 0.5\n"),
    OBJECT(28, "PurrWheelCollider") BODY(28) BOX(28) TWIN(28, 4, PURR_WHEEL_COLLIDER_YAML, "  m_Radius: 0.5\n"),
    OBJECT(29, "Rolling") TWIN(29, 2, PURR_WHEEL_COLLIDER_YAML, "  m_Radius: 0.5\n"),
    OBJECT(17, "CharacterController") COMPONENT(17, 2, "CharacterController", "  m_Height: 2\n  m_Radius: 0.5\n"),
    OBJECT(72, "PurrCharacterController") TWIN(72, 2, PURR_CHARACTER_CONTROLLER_YAML, "  m_Height: 2\n  m_Radius: 0.5\n"),
    JOINT(18, "PurrHingeJoint", PURR_HINGE_JOINT_YAML, "  m_Axis: {x: 1, y: 0, z: 0}\n  m_UseLimits: 0\n  m_UseSpring: 0\n  m_UseMotor: 0\n"),
    JOINT(19, "PurrFixedJoint", PURR_FIXED_JOINT_YAML, ""),
    JOINT(20, "PurrSpringJoint", PURR_SPRING_JOINT_YAML, "  m_Spring: 10\n  m_Damper: 0.2\n  m_MinDistance: 0\n  m_MaxDistance: 0\n"),
    JOINT(21, "PurrCharacterJoint", PURR_CHARACTER_JOINT_YAML, ""),
    JOINT(22, "PurrConfigurableJoint", PURR_CONFIGURABLE_JOINT_YAML, FREE),
    OBJECT(23, "ArticulationBody") COMPONENT(23, 2, "ArticulationBody", "  m_Mass: 1\n"),
    OBJECT(24, "Cloth") COMPONENT(24, 2, "Cloth", "  m_StretchingStiffness: 1\n"),
    OBJECT(25, "ConstantForce") BODY(25) BOX(25) COMPONENT(25, 4, "ConstantForce", "  m_Force: {x: 0, y: 1, z: 0}\n"),
    OBJECT(30, "PurrRigidbody2D") BODY2D(30) BOX2D(30),
    OBJECT(31, "BoxCollider2D") BOX2D(31),
    OBJECT(32, "CircleCollider2D") COMPONENT(32, 2, "CircleCollider2D", "  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Radius: 0.5\n"),
    OBJECT(33, "CapsuleCollider2D")
    COMPONENT(33, 2, "CapsuleCollider2D", "  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 0.5, y: 1}\n  m_Direction: 0\n"),
    OBJECT(34, "PolygonCollider2D")
    COMPONENT(34, 2, "PolygonCollider2D", "  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Points:\n    m_Paths:\n"
                                          "    - - {x: 0, y: 0}\n      - {x: 1, y: 0}\n      - {x: 1, y: 1}\n      - {x: 0, y: 1}\n"),
    OBJECT(35, "EdgeCollider2D")
    COMPONENT(35, 2, "EdgeCollider2D", "  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_EdgeRadius: 0\n  m_Points:\n"
                                       "  - {x: 0, y: 0}\n  - {x: 2, y: 0}\n"),
    JOINT2D(36, "PurrHingeJoint2D", PURR_HINGE_JOINT_2D_YAML, ""),
    JOINT2D(37, "PurrFixedJoint2D", PURR_FIXED_JOINT_2D_YAML, ""),
    JOINT2D(38, "PurrDistanceJoint2D", PURR_DISTANCE_JOINT_2D_YAML, "  m_Distance: 1\n"),
    JOINT2D(39, "PurrSpringJoint2D", PURR_SPRING_JOINT_2D_YAML, "  m_Distance: 1\n  m_Frequency: 1\n"),
    JOINT2D(40, "PurrSliderJoint2D", PURR_SLIDER_JOINT_2D_YAML, ""),
    JOINT2D(41, "PurrWheelJoint2D", PURR_WHEEL_JOINT_2D_YAML, ""),
    JOINT2D(42, "PurrFrictionJoint2D", PURR_FRICTION_JOINT_2D_YAML, ""),
    OBJECT(44, "AreaEffector2D") COMPONENT(44, 2, "BoxCollider2D", "  m_IsTrigger: 1\n  m_UsedByEffector: 1\n  m_Size: {x: 1, y: 1}\n")
    COMPONENT(44, 3, "AreaEffector2D", "  m_ForceMagnitude: 1\n"),
    OBJECT(45, "PlatformEffector2D") COMPONENT(45, 2, "BoxCollider2D", "  m_IsTrigger: 0\n  m_UsedByEffector: 1\n  m_Size: {x: 1, y: 1}\n")
    COMPONENT(45, 3, "PlatformEffector2D", "  m_UseOneWay: 1\n  m_SurfaceArc: 180\n"),
    // A composite on the Static Rigidbody2D Unity requires of it, which keeps nothing Unity's, and a tilemap: the shapes
    // the editor exported of each (below)
    OBJECT(46, "CompositeCollider2D") COMPONENT(46, 2, "Rigidbody2D", "  m_BodyType: 2\n  m_Simulated: 1\n")
    COMPONENT(46, 3, "CompositeCollider2D", "  m_GeometryType: 1\n"),
    OBJECT(47, "TilemapCollider2D") COMPONENT(47, 2, "TilemapCollider2D", "  m_CompositeOperation: 0\n"),
    // What walks a NavMesh, which this game's code does (below), and what's in its way
    OBJECT(48, "PurrNavMeshAgent") TWIN(48, 2, "MonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " PURR_NAVMESH_AGENT_GUID ", type: 3}\n", "  m_Speed: 2\n"),
    OBJECT(49, "NavMeshObstacle") "--- !u!208 &4902\nNavMeshObstacle:\n  m_GameObject: {fileID: 4900}\n  m_Enabled: 1\n  m_Carve: 1\n",
    OBJECT(56, "NavMeshLink") TWIN(56, 2, "MonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " NAVMESH_LINK_GUID ", type: 3}\n", "  m_SerializedVersion: 1\n"),
    OBJECT(57, "OffMeshLink") "--- !u!191 &5702\nOffMeshLink:\n  m_GameObject: {fileID: 5700}\n  m_Enabled: 1\n  m_Start: {fileID: 5601}\n  m_End: {fileID: 5701}\n",
    // A Tilemap and a Grid, which this game's code uses (below)
    OBJECT(52, "Grid") "--- !u!156049354 &5202\nGrid:\n  m_GameObject: {fileID: 5200}\n  m_CellSize: {x: 1, y: 1, z: 0}\n",
    OBJECT(53, "Tilemap") "--- !u!156049354 &5302\nGrid:\n  m_GameObject: {fileID: 5300}\n  m_CellSize: {x: 1, y: 1, z: 0}\n"
    "--- !u!1839735485 &5303\nTilemap:\n  m_GameObject: {fileID: 5300}\n  m_Enabled: 1\n  m_Tiles: {}\n",
    // Its physics Unity's, by the package's UnityOnlyPhysics above it
    "--- !u!1 &5000\nGameObject:\n  m_Component:\n  - component: {fileID: 5001}\n  m_Name: Kept\n  m_IsActive: 1\n"
    "--- !u!4 &5001\nTransform:\n  m_GameObject: {fileID: 5000}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 5101}\n"
    "  m_Father: {fileID: 0}\n"
    "--- !u!114 &5002\nMonoBehaviour:\n  m_GameObject: {fileID: 5000}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ONLY_PHYSICS_GUID ", type: 3}\n"
    CHILD(51, "Ball", 5001) BODY(51) BOX(51),
    // The editorial kinds on an entity, and a plain object's renderer
    OBJECT(60, "Walker") BODY(60) BOX(60) COMPONENT(60, 4, "NavMeshAgent", "  m_Speed: 3.5\n")
    COMPONENT(60, 5, "Animator", "  m_ApplyRootMotion: 1\n"),
    OBJECT(61, "Floater") BODY2D(61) BOX2D(61) COMPONENT(61, 4, "ConstantForce2D", "  m_Force: {x: 0, y: 1}\n"),
    OBJECT(62, "Lamp") COMPONENT(62, 2, "MeshRenderer", "  m_Materials: []\n"),
    NULL,
};

// What the bake writes of each kind it takes, in the entity of the object named for it
static const struct {
    const char *kind, *written;
} kinds_written[] = {
    {"PurrRigidbody", "Box3D.Body"}, {"BoxCollider", "Box3D.Box"}, {"SphereCollider", "Box3D.Sphere"},
    {"CapsuleCollider", "Box3D.Capsule"}, {"CharacterController", "Box3D.CharacterController"}, {"PurrCharacterController", "Box3D.CharacterController"},
    {"MeshCollider", "Box3D.MeshCollider"}, {"TerrainCollider", "Box3D.HeightFieldCollider"},
    {"PurrWheelCollider", "Box3D.Wheel"}, {"PurrHingeJoint", "Box3D.RevoluteJoint"}, {"PurrFixedJoint", "Box3D.WeldJoint"},
    {"PurrSpringJoint", "Box3D.DistanceJoint"}, {"PurrCharacterJoint", "Box3D.SphericalJoint"}, {"PurrConfigurableJoint", "Box3D."},
    {"PurrRigidbody2D", "Box2D.Body"}, {"BoxCollider2D", "Box2D.Box"}, {"CircleCollider2D", "Box2D.Circle"},
    {"CapsuleCollider2D", "Box2D.Capsule"}, {"PolygonCollider2D", "Box2D.Polygon"}, {"EdgeCollider2D", "Box2D.Segment"},
    {"PurrHingeJoint2D", "Box2D.RevoluteJoint"}, {"PurrFixedJoint2D", "Box2D.WeldJoint"}, {"PurrDistanceJoint2D", "Box2D.DistanceJoint"},
    {"PurrSpringJoint2D", "Box2D.DistanceJoint"}, {"PurrSliderJoint2D", "Box2D.PrismaticJoint"}, {"PurrWheelJoint2D", "Box2D.WheelJoint"},
    {"PurrFrictionJoint2D", "Box2D.MotorJoint"}, {"PlatformEffector2D", "Box2D.OneWay"},
    {"TilemapCollider2D", "Box2D.Polygon"}, {"CompositeCollider2D", "Box2D.Polygon"},
    {"PurrNavMeshAgent", "Navigation.Agent"}, {"NavMeshObstacle", "Navigation.Obstacle"},
    {"NavMeshLink", "Navigation.Link"}, {"OffMeshLink", "Navigation.Link"},
    {"Tilemap", "Tiles.Tilemap"}, {"Grid", "Tiles.CellGrid"},
};

// The scene's text of the root entity `name`, up to its closing brace (malloc'd), or NULL
static char *entity_text(const char *scene, const char *name)
{
    char head[128];
    snprintf(head, sizeof head, "    entity %s // %s\n", name, name);
    const char *at = scene ? strstr(scene, head) : NULL;
    const char *end = at ? strstr(at, "\n    }\n") : NULL;
    if (!end) return NULL;
    const size_t n = (size_t)(end - at);
    char *out = malloc(n + 1);
    if (!out) abort();
    memcpy(out, at, n);
    out[n] = '\0';
    return out;
}

static const json *object_at(const json *objects, const char *path)
{
    for (int i = 0; objects && objects->kind == JSON_ARRAY && i < objects->count; i++) {
        if (strcmp(field(objects->items[i], "path"), path) == 0) return objects->items[i];
    }
    return NULL;
}

// Whether the record's notes of `object` name `component`
static bool noted(const json *object, const char *component)
{
    const json *notes = json_get(object, "notes");
    for (int i = 0; notes && notes->kind == JSON_ARRAY && i < notes->count; i++) {
        if (strcmp(field(notes->items[i], "component"), component) == 0) return true;
    }
    return false;
}

static bool listed(const json *list, const char *value)
{
    for (int i = 0; list && list->kind == JSON_ARRAY && i < list->count; i++) {
        if (strcmp(json_str(list->items[i]) ? json_str(list->items[i]) : "", value) == 0) return true;
    }
    return false;
}

// Each kind the bake reads on an object of its own: what --kinds says of it is what the bake did, read in its text
// and its record. A kind it takes is written as its package's component, and nothing is said of it at the object; a kind
// left out is said at the object, in the record, with the component it's of. Every kind unity_kinds_known names has
// its object here, so a kind the bake comes to read without an answer, or an answer without its object, fails.
// The record says each object's kinds, whether it's an entity and why, the body its colliders are on; an object under
// UnityOnlyPhysics is none, and says why; the editorial kinds are said nothing of (the bake has no code for them); a
// plain object's renderer is no object of the record. Seen failing with physics_warn's line to hints_note taken out
// (every left kind unnoted) and with a kind's words left out of hints_becomes.
PURR_TEST(unity_kinds_and_the_record_hold_to_the_bake)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    sys_remove_tree(KINDS_SCRATCH);
    sys_mkdirs(KINDS_SCRATCH "/Assets");
    size_t size = 1;
    for (int i = 0; kinds_scene[i]; i++) size += strlen(kinds_scene[i]);
    char *whole = malloc(size);
    if (!whole) abort();
    whole[0] = '\0';
    for (int i = 0; kinds_scene[i]; i++) strcat(whole, kinds_scene[i]);
    sys_write_text(KINDS_SCRATCH "/Assets/Kinds.unity", whole);
    free(whole);
    sys_write_text(KINDS_SCRATCH "/Assets/Kinds.unity.meta", "fileFormatVersion: 2\nguid: 4b1d5000000000000000000000000001\n");
    // Write source assets before their exported mesh/terrain files so a clock tick between writes can't mark the export stale
    sys_write_text(KINDS_SCRATCH "/Assets/Ground.asset", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!156 &15600000\n"
                                                         "TerrainData:\n  m_Name: Ground\n");
    sys_write_text(KINDS_SCRATCH "/Assets/Ground.asset.meta", "fileFormatVersion: 2\nguid: 4b1d5000000000000000000000000003\n");
    // The MeshCollider's mesh, Unity's cube, as the editor exports it: one triangle
    static const unsigned char triangle[72] = {'P', 'U', 'R', 'R', 'M', 'E', 'S', 'H', 1, 0, 0, 0, 3, 0, 0, 0, 3, 0, 0, 0,
                                               [36] = 0, 0, 0x80, 0x3f, [56] = 0, 0, 0x80, 0x3f, [64] = 2, [68] = 1};
    sys_mkdirs(KINDS_SCRATCH "/Library/Purr/meshes");
    sys_write_file(KINDS_SCRATCH "/Library/Purr/meshes/0000000000000000e000000000000000_10202.mesh", (const char *)triangle,
                   sizeof triangle);
    // The TerrainCollider's terrain, as the editor exports it: two by two heights, flat
    static const unsigned char flat[52] = {'P', 'U', 'R', 'R', 'T', 'E', 'R', 'R', 1, 0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0,
                                           [24] = 0, 0, 0x80, 0x3f, 0, 0, 0x80, 0x3f, 0, 0, 0x80, 0x3f};
    sys_write_file(KINDS_SCRATCH "/Library/Purr/meshes/4b1d5000000000000000000000000003_15600000.terrain", (const char *)flat,
                   sizeof flat);
    // The composite's and the tilemap's shapes, as the editor exports them: a square
    sys_write_text(KINDS_SCRATCH "/Library/Purr/meshes/4b1d5000000000000000000000000001_4603.shapes2d",
                   "PURRSHAPES2D 1\np 0 4 1 0 1 1 0 1 0 0\n");
    sys_write_text(KINDS_SCRATCH "/Library/Purr/meshes/4b1d5000000000000000000000000001_4702.shapes2d",
                   "PURRSHAPES2D 1\np 0 4 1 0 1 1 0 1 0 0\n");
    // The Grids and the Tilemap, as the editor exports them: squares a meter wide, and no tile
    static const char *const maps[] = {"5202", "5302", "5303"};
    for (size_t i = 0; i < sizeof maps / sizeof maps[0]; i++) {
        char path[512];
        snprintf(path, sizeof path, KINDS_SCRATCH "/Library/Purr/meshes/4b1d5000000000000000000000000001_%s.tiles", maps[i]);
        sys_write_text(path, "PURRTILES 2\nlayout 1 0 0 1 0 0 0 0 0 0\noutline 4 0 0 1 0 1 1 0 1\nlattice 1\nanchor 0.5 0.5\nmiddle 0.5 0.5 0\n"
                             "depth 1\naxes 0 1 2\nsize 1 1 0\ngap 0 0 0\nbounds 0 0 0 0 0 1\n");
    }
    // Its code sends agents, over ground it makes, and uses tilemaps
    sys_mkdirs(KINDS_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(KINDS_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
                   "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"navigation_agents\": true, \"navigation_ground\": [null], \"tilemaps\": true}\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(KINDS_SCRATCH "/Assets", packages, 2, &s));
    PURR_REQUIRE(s.objects != NULL);
    const char *scene = NULL;
    for (int i = 0; i < s.count; i++) {
        if (strcmp(s.items[i].path, "Assets/Kinds.unity") == 0) scene = s.items[i].text;
    }
    PURR_REQUIRE(scene != NULL);
    char *record = s.objects;
    const json *root = json_parse(record, strlen(record));
    PURR_CHECK(json_int(json_get(root, "version"), 0) == 1);
    const json *assets = json_get(root, "assets");
    PURR_REQUIRE(assets && assets->kind == JSON_ARRAY && assets->count == 1);
    const json *asset = assets->items[0];
    PURR_CHECK(strcmp(field(asset, "guid"), "4b1d5000000000000000000000000001") == 0);
    PURR_CHECK(strcmp(field(asset, "path"), "Assets/Kinds.unity") == 0 && truth(asset, "scene"));
    const json *objects = json_get(asset, "objects");
    const char *names[128];
    const int count = unity_kinds_known(names, 128);
    for (int i = 0; i < count; i++) {
        const char *kind = names[i];
        if (strcmp(kind, "Transform") == 0 || strcmp(kind, "RectTransform") == 0 || strcmp(kind, "PurrEntity") == 0
            || strcmp(kind, "UnityOnlyPhysics") == 0)
            continue; // The objects' own, and the package's, below
        char *text = unity_kinds(kind);
        char *own = malloc(strlen(text) + 1);
        if (!own) abort();
        strcpy(own, text);
        free(text);
        // (the record's parse stays: json_release is at the end)
        const json *answers = json_get(json_parse(own, strlen(own)), "kinds");
        const json *a = answers && answers->count == 1 ? answers->items[0] : NULL;
        const json *object = object_at(objects, kind);
        if (!object) printf("    no object of the record is named %s, as a kind the bake reads (add it to the scene)\n", kind);
        PURR_CHECK(a && object && (unphysical(kind) ? listed(json_get(object, "why"), unphysical(kind)) : listed(json_get(object, "kinds"), kind)));
        if (!a || !object) continue;
        if (strcmp(kind, "Rigidbody") == 0 || strcmp(kind, "Rigidbody2D") == 0) {
            // Unity's own body: Unity's, with its collider, and no entity of the match is made of the object
            const bool ok = strcmp(field(a, "word"), "unity") == 0 && truth(a, "keeps") && !truth(object, "entity")
                            && listed(json_get(object, "why"), "unityOnly") && !field(object, "body")[0] && !field(object, "body2d")[0]
                            && !entity_text(scene, kind) && json_get(object, "notes")->count == 0;
            if (!ok) printf("    %s, Unity's own, has the record %s\n", kind, own);
            PURR_CHECK(ok);
        } else if (strcmp(field(a, "word"), "simulated") == 0) {
            const char *written = NULL;
            for (size_t k = 0; k < sizeof kinds_written / sizeof kinds_written[0]; k++) {
                if (strcmp(kinds_written[k].kind, kind) == 0) written = kinds_written[k].written;
            }
            char *entity = entity_text(scene, kind);
            const bool ok = written && entity && strstr(entity, written) && !noted(object, kind) && truth(object, "entity");
            if (!ok) printf("    %s, simulated, is written as:\n%s\n    and its record is %s\n", kind, entity ? entity : "(none)", own);
            PURR_CHECK(ok);
            free(entity);
        } else {
            const bool ok = strcmp(field(a, "word"), "left") == 0 && noted(object, kind);
            if (!ok) printf("    %s, left out, has no note in the record\n", kind);
            PURR_CHECK(ok);
        }
        free(own);
    }
    // Why each is an entity, its Transform, its body
    const json *rb = object_at(objects, "PurrRigidbody");
    PURR_CHECK(rb && truth(rb, "entity") && truth(rb, "transform") && listed(json_get(rb, "why"), "body")
               && strcmp(field(rb, "body"), "own") == 0 && !field(rb, "body2d")[0]);
    PURR_CHECK(rb && listed(json_get(rb, "kinds"), "BoxCollider") && json_get(rb, "kinds")->count == 2);
    const json *box = object_at(objects, "BoxCollider");
    PURR_CHECK(box && truth(box, "entity") && strcmp(field(box, "body"), "static") == 0);
    PURR_CHECK(box && !truth(box, "transform")); // Scenery of a scene, which keeps no Transform (physics_no_transform)
    const json *rb2 = object_at(objects, "PurrRigidbody2D");
    PURR_CHECK(rb2 && listed(json_get(rb2, "why"), "body2d") && strcmp(field(rb2, "body2d"), "own") == 0);
    // A MeshCollider with no mesh makes no entity, and is said
    const json *mesh = object_at(objects, "Meshless");
    PURR_CHECK(mesh && !truth(mesh, "entity") && json_get(mesh, "why")->count == 0 && noted(mesh, "MeshCollider"));
    const json *terrain = object_at(objects, "Terrainless");
    PURR_CHECK(terrain && !truth(terrain, "entity") && json_get(terrain, "why")->count == 0 && noted(terrain, "TerrainCollider"));
    // Under UnityOnlyPhysics: no entity, and why; the package's component is no kind of the record's but of the object
    const json *ball = object_at(objects, "Kept/Ball");
    PURR_CHECK(ball && !truth(ball, "entity") && listed(json_get(ball, "why"), "unityOnly") && !field(ball, "body")[0]);
    const json *kept = object_at(objects, "Kept");
    PURR_CHECK(kept && listed(json_get(kept, "kinds"), "UnityOnlyPhysics") && !truth(kept, "entity"));
    // A wheel is on its object's body, and one with no body above it is an entity that nothing stands on, which is said
    const json *wheel = object_at(objects, "PurrWheelCollider"), *rolling = object_at(objects, "Rolling");
    PURR_CHECK(wheel && strcmp(field(wheel, "body"), "own") == 0);
    PURR_CHECK(rolling && truth(rolling, "entity") && truth(rolling, "transform") && !field(rolling, "body")[0] && noted(rolling, "PurrWheelCollider"));
    // The editorial kinds: the bake says nothing of them, and they're none of its kinds
    const json *walker = object_at(objects, "Walker");
    PURR_CHECK(walker && truth(walker, "entity") && json_get(walker, "notes")->count == 0);
    PURR_CHECK(walker && !listed(json_get(walker, "kinds"), "NavMeshAgent") && !listed(json_get(walker, "kinds"), "Animator"));
    const json *floater = object_at(objects, "Floater");
    PURR_CHECK(floater && truth(floater, "entity") && json_get(floater, "notes")->count == 0);
    // Nothing to say of a plain object
    PURR_CHECK(object_at(objects, "Lamp") == NULL);
    // A CharacterController is the simulation's, a body of its own its code moves, with nothing to say of it
    const json *controller = object_at(objects, "CharacterController");
    PURR_CHECK(controller && truth(controller, "entity") && listed(json_get(controller, "why"), "body"));
    PURR_CHECK(controller && strcmp(field(controller, "body"), "controller") == 0 && json_get(controller, "notes")->count == 0);
    // Each note's words are the bake's own: the ArticulationBody's, as physics_left has them
    const json *articulation = object_at(objects, "ArticulationBody");
    const json *notes = articulation ? json_get(articulation, "notes") : NULL;
    PURR_CHECK(notes && notes->count == 1 && strcmp(field(notes->items[0], "what"), "an ArticulationBody") == 0
               && strncmp(field(notes->items[0], "why"), "which isn't supported", 21) == 0);
    json_release();
    unity_sources_free(&s);
    // A project with no prefab or scene of the simulation's has an empty record
    sys_remove_tree(KINDS_SCRATCH);
    sys_mkdirs(KINDS_SCRATCH "/Assets");
    PURR_REQUIRE(unity_assets_read(KINDS_SCRATCH "/Assets", packages, 2, &s));
    PURR_CHECK(s.objects && strcmp(s.objects, "{\"version\": 1, \"assets\": []}\n") == 0);
    unity_sources_free(&s);
    sys_remove_tree(KINDS_SCRATCH);
}

// A prefab's root is its entity whatever it holds, and its objects' paths are from it; an object under one whose
// record says something is reached through objects that say nothing. Seen failing with the root left out of the record.
PURR_TEST(unity_record_of_a_prefab)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    sys_remove_tree(KINDS_SCRATCH);
    sys_mkdirs(KINDS_SCRATCH "/Assets");
    sys_write_text(KINDS_SCRATCH "/Assets/Crate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  m_Name: Crate\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 201}\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  m_Name: Lid\n  m_IsActive: 1\n"
        "--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 301}\n"
        "  m_Father: {fileID: 101}\n"
        "--- !u!4 &301\nTransform:\n  m_GameObject: {fileID: 300}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 1, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 201}\n"
        "--- !u!1 &300\nGameObject:\n  m_Component:\n  - component: {fileID: 301}\n  m_Name: Knob\n  m_IsActive: 1\n"
        BODY(3) BOX(3));
    sys_write_text(KINDS_SCRATCH "/Assets/Crate.prefab.meta", "fileFormatVersion: 2\nguid: 4b1d5000000000000000000000000002\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(KINDS_SCRATCH "/Assets", packages, 1, &s));
    const json *root = json_parse(s.objects, strlen(s.objects));
    const json *assets = json_get(root, "assets");
    PURR_REQUIRE(assets && assets->count == 1);
    PURR_CHECK(!truth(assets->items[0], "scene") && strcmp(field(assets->items[0], "path"), "Assets/Crate.prefab") == 0);
    const json *objects = json_get(assets->items[0], "objects");
    const json *crate = object_at(objects, "");
    PURR_CHECK(crate && truth(crate, "entity") && listed(json_get(crate, "why"), "prefab") && truth(crate, "transform"));
    PURR_CHECK(object_at(objects, "Lid") == NULL); // Nothing to say of it
    const json *knob = object_at(objects, "Lid/Knob");
    PURR_CHECK(knob && truth(knob, "entity") && strcmp(field(knob, "body"), "own") == 0);
    json_release();
    unity_sources_free(&s);
    sys_remove_tree(KINDS_SCRATCH);
}
