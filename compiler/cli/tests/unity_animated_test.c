// A collider that an Animator or an Animation of Unity's moves, baked (unity_animated.inc): the match plays neither, so
// the collider stays where the scene has it while the platform goes up and down, and the build says so. Nothing is baked
// another way for it.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "packages.h"
#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"
#include "unity_twin_yaml.h"

#ifdef _WIN32
#include <io.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#else
#include <unistd.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#endif

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

// The bake of the project whose Assets folder is `assets`, and what it said on stderr, into `said` (its line ends '\n'
// alone). Gives whether it read it.
static bool bake_saying(const char *assets, unity_sources *s, char *said, const size_t capacity)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(assets, packages, 2, s);
    fflush(stderr);
    test_dup2(saved, test_fileno(stderr));
    test_close(saved);
    rewind(capture);
    size_t n = 0;
    for (int c; (c = fgetc(capture)) != EOF;) {
        if (c != '\r' && n + 1 < capacity) said[n++] = (char)c;
    }
    said[n] = '\0';
    fclose(capture);
    return read;
}

// Whether the bake of `root` says `expected` and nothing else, printing what it said where it doesn't
static bool bakes_saying(const char *root, const char *expected)
{
    static char said[8192];
    char *assets = path_join(root, "Assets");
    unity_sources s = {0};
    const bool read = bake_saying(assets, &s, said, sizeof said);
    unity_sources_free(&s);
    free(assets);
    if (read && strcmp(said, expected) == 0) return true;
    printf("    the bake said:\n%s\n    not:\n%s\n", said, expected);
    return false;
}

// ...or says `part`, whatever else
static bool bakes_with(const char *root, const char *part)
{
    static char said[8192];
    char *assets = path_join(root, "Assets");
    unity_sources s = {0};
    const bool read = bake_saying(assets, &s, said, sizeof said);
    unity_sources_free(&s);
    free(assets);
    if (read && strstr(said, part)) return true;
    printf("    the bake said:\n%s\n    without:\n%s\n", said, part);
    return false;
}

static void put(const char *root, const char *file, const char *text)
{
    char *path = path_join(root, file);
    char *dir = path_dir(path);
    sys_mkdirs(dir);
    sys_write_text(path, text);
    free(dir);
    free(path);
}

static char *scratch(const char *name)
{
    char *root = path_join(PURR_UNITY_ANIMATED_SCRATCH, name);
    sys_remove_tree(root);
    sys_mkdirs(root);
    return root;
}

#define YAML_HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
#define LIFT_GUID "7e570000000000000000000000000001"
#define YARD_GUID "7e570000000000000000000000000002"
#define FLOOR_GUID "7e570000000000000000000000000003"
#define DECK_GUID "7e570000000000000000000000000004"
#define DOOR_GUID "7e57000000000000000000000000cafe" // A script
#define UP_GUID "7e570000000000000000000000000011"    // A clip
#define STILL_GUID "7e570000000000000000000000000012" // ...and another
#define PLAYS_GUID "7e570000000000000000000000000021" // A controller
#define OTHER_GUID "7e570000000000000000000000000022" // ...and another
#define ASSET(id, guid) "{fileID: " id ", guid: " guid ", type: 2}"
#define CLIP(guid) ASSET("7400000", guid)
#define NONE "{fileID: 0}"

// ---- Clips and controllers, as Unity saves them ----

#define A_KEY(time, value) "      - serializedVersion: 3\n        time: " time "\n        value: {" value "}\n        tangentMode: 0\n"
#define A_CURVE_ORDERED(path, order, keys)                                                                             \
    "  - curve:\n      serializedVersion: 2\n      m_Curve:\n" keys "      m_PreInfinity: 2\n      m_PostInfinity: 2\n"  \
    "      m_RotationOrder: " order "\n    path: " path "\n"
#define A_CURVE(path, keys) A_CURVE_ORDERED(path, "4", keys)
#define UP(path) A_CURVE(path, A_KEY("0", "x: 0, y: 0, z: 0") A_KEY("1", "x: 0, y: 3, z: 0"))
#define KEPT_AT(path, value) A_CURVE(path, A_KEY("0", value) A_KEY("1", value))
#define TURNED(path, axis) A_CURVE(path, A_KEY("0", "x: 0, y: 0, z: 0, w: 1") A_KEY("1", axis ": 0.70710677, w: 0.70710677"))
#define ROUND(path, axis) A_CURVE(path, A_KEY("0", "x: 0, y: 0, z: 0") A_KEY("1", axis ": 360"))
// A curve of anything else: what it's of, by Unity's number of its class and its script, from one value to another
#define A_SET_KEY(time, value) "      - serializedVersion: 3\n        time: " time "\n        value: " value "\n        inSlope: Infinity\n"
#define A_SET_OF(path, class_id, script, attribute, from, to)                                                          \
    "  - serializedVersion: 2\n    curve:\n      serializedVersion: 2\n      m_Curve:\n" A_SET_KEY("0", from) A_SET_KEY("0.5", to) \
    "      m_PreInfinity: 2\n      m_PostInfinity: 2\n      m_RotationOrder: 4\n    attribute: " attribute "\n    path: " path "\n" \
    "    classID: " class_id "\n    script: " script "\n    flags: 16\n"
#define A_SET(path, class_id, attribute, from, to) A_SET_OF(path, class_id, NONE, attribute, from, to)

// A clip's own curves, each sort's or NULL
typedef struct clip {
    const char *moves, *turns, *angles, *sizes, *sets;
    bool legacy; // One an Animation plays, and an Animator doesn't
} clip;

static void clip_lines(char *out, const size_t size, const char *id, const char *name, const clip c)
{
    snprintf(out, size, "--- !u!74 &%s\nAnimationClip:\n  m_Name: %s\n  serializedVersion: 7\n  m_Legacy: %d\n"
                        "  m_RotationCurves:%s%s  m_CompressedRotationCurves: []\n  m_EulerCurves:%s%s  m_PositionCurves:%s%s  m_ScaleCurves:%s%s"
                        "  m_FloatCurves:\n" A_SET("Lamp", "108", "m_Intensity", "0", "1") "%s" A_SET("Lamp", "23", "m_Enabled", "0", "1")
                        "  m_PPtrCurves: []\n  m_EditorCurves:\n" A_SET("Panel", "1", "m_IsActive", "0", "1"),
             id, name, c.legacy, c.turns ? "\n" : " []\n", c.turns ? c.turns : "", c.angles ? "\n" : " []\n", c.angles ? c.angles : "",
             c.moves ? "\n" : " []\n", c.moves ? c.moves : "", c.sizes ? "\n" : " []\n", c.sizes ? c.sizes : "", c.sets ? c.sets : "");
}

static void meta(const char *root, const char *file, const char *guid)
{
    char path[128], text[128];
    snprintf(path, sizeof path, "Assets/%s.meta", file);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    put(root, path, text);
}

static void clip_file(const char *root, const char *name, const char *guid, const clip c)
{
    char lines[8192], text[8400], file[64], path[128];
    clip_lines(lines, sizeof lines, "7400000", name, c);
    snprintf(text, sizeof text, "%s%s", YAML_HEAD, lines);
    snprintf(file, sizeof file, "%s.anim", name);
    snprintf(path, sizeof path, "Assets/%s", file);
    put(root, path, text);
    meta(root, file, guid);
}

// A controller of one state, which plays `motion`, and `more` in its file
static void controller_file(const char *root, const char *name, const char *guid, const char *motion, const char *more)
{
    char text[8192], file[64], path[128];
    snprintf(text, sizeof text, "%s--- !u!91 &9100000\nAnimatorController:\n  m_Name: %s\n  m_AnimatorParameters: []\n  m_AnimatorLayers:\n"
                                "  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1107}\n    m_Motions: []\n"
                                "--- !u!1107 &1107\nAnimatorStateMachine:\n  m_ChildStates:\n  - m_State: {fileID: 1102}\n"
                                "--- !u!1102 &1102\nAnimatorState:\n  m_Name: Plays\n  m_Motion: %s\n%s", YAML_HEAD, name, motion, more);
    snprintf(file, sizeof file, "%s.controller", name);
    snprintf(path, sizeof path, "Assets/%s", file);
    put(root, path, text);
    meta(root, file, guid);
}

// ---- A lift, and a yard with some ----

// Object `id`00, its Transform `id`01 under `father` with `children`, and its other components' lines
#define AN_OBJECT(id, name, active, components, children, father)                                                      \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" components                 \
    "  m_Name: " name "\n  m_IsActive: " active "\n"                                                                   \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n"              \
    "  m_Father: {fileID: " father "}\n"
#define A_COMPONENT(id) "  - component: {fileID: " #id "}\n"
#define A_COLLIDER(class, kind, id, object, more)                                                                      \
    "--- !u!" class " &" #id "\n" kind ":\n  m_GameObject: {fileID: " #object "}\n  m_IsTrigger: 0\n  m_Enabled: 1\n" more
#define A_BOX(id, object) A_COLLIDER("65", "BoxCollider", id, object, "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n")
#define A_BOX_2D(id, object) A_COLLIDER("61", "BoxCollider2D", id, object, "  m_Density: 1\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n")
#define A_CIRCLE(id, object, offset) A_COLLIDER("58", "CircleCollider2D", id, object, "  m_Density: 1\n  m_Offset: {" offset "}\n  m_Radius: 0.5\n")
#define A_SPHERE(id, object, center) A_COLLIDER("135", "SphereCollider", id, object, "  m_Radius: 0.5\n  m_Center: {" center "}\n")
#define A_CAPSULE(id, object, axis) A_COLLIDER("136", "CapsuleCollider", id, object, "  m_Radius: 0.5\n  m_Height: 2\n  m_Direction: " axis "\n  m_Center: {x: 0, y: 1, z: 0}\n")
#define A_CONTROLLER(id, object)                                                                                       \
    "--- !u!143 &" #id "\nCharacterController:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Height: 2\n"   \
    "  m_Radius: 0.5\n  m_SlopeLimit: 45\n  m_StepOffset: 0.3\n  m_SkinWidth: 0.08\n  m_MinMoveDistance: 0.001\n"        \
    "  m_Center: {x: 0, y: 0, z: 0}\n"
#define AN_ANIMATOR_WITH(enabled, avatar, controller, steps)                                                           \
    "--- !u!95 &104\nAnimator:\n  m_GameObject: {fileID: 100}\n  m_Enabled: " enabled "\n  m_Avatar: " avatar "\n"        \
    "  m_Controller: " controller "\n  m_CullingMode: 0\n  m_ApplyRootMotion: " steps "\n"
#define AN_ANIMATOR AN_ANIMATOR_WITH("1", NONE, ASSET("9100000", PLAYS_GUID), "0")
#define AN_ANIMATION(clip, clips)                                                                                      \
    "--- !u!111 &104\nAnimation:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  serializedVersion: 4\n"                \
    "  m_Animation: " clip "\n  m_Animations:" clips "\n  m_PlayAutomatically: 1\n"

// What Lift has, and Panel under it, each its own component's lines or ""
typedef struct lift {
    const char *collider, *player, *more, *panel;
    bool off, panel_off; // The object is
} lift;

static void lift_prefab(const char *root, const lift l)
{
    char text[8192];
    snprintf(text, sizeof text, "%s"
             AN_OBJECT(1, "Lift", "%d", "%s%s%s", "\n  - {fileID: 201}", "0") "%s%s%s"
             AN_OBJECT(2, "Panel", "%d", "%s", " []", "101") "%s",
             YAML_HEAD, l.collider ? A_COMPONENT(103) : "", l.player ? A_COMPONENT(104) : "", l.more ? A_COMPONENT(105) : "", !l.off,
             l.collider ? l.collider : "", l.player ? l.player : "", l.more ? l.more : "", l.panel ? A_COMPONENT(203) : "", !l.panel_off, l.panel ? l.panel : "");
    put(root, "Assets/Lift.prefab", text);
    meta(root, "Lift.prefab", LIFT_GUID);
}

#define SAYS(file, object, what, write)                                                                                \
    file ": warning: " object " has " what ", but the simulation doesn't play it, so the collider stays put. " write     \
    ", or if only its looks should move, animate a child that has no collider\n"
#define LIFT_SAYS(what, write) SAYS("Assets/Lift.prefab", "Lift (\"\")", what, write)
#define YARD_SAYS(object, what, write) SAYS("Assets/Yard.unity", object " (\"" object "\")", what, write)
#define MOVE(it) "Move " it " in a [Simulate] method with MovePosition on a kinematic PurrRigidbody instead"
#define MOVE_IT MOVE("it")
#define TURN_IT "Turn it in a [Simulate] method with MoveRotation on a kinematic PurrRigidbody instead"
#define SIZE(its) "Set " its " transform.localScale in a [Simulate] method instead"
#define SIZE_IT SIZE("its")
#define LIFT_SAYS_UP LIFT_SAYS("an Animator whose clip Up moves its BoxCollider", MOVE_IT)

static const clip MOVES_UP = {.moves = UP("")};

// The clip a controller's state plays moves Lift, and its box in the match doesn't go along: in 3D and in 2D, a character
// too. An Animation's clip does the same, the one it starts with or another of its list
PURR_TEST(unity_a_collider_an_animator_moves_is_said)
{
    char *root = scratch("said");
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP));
    lift_prefab(root, (lift){.collider = A_BOX_2D(103, 100), .player = AN_ANIMATOR});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Up moves its BoxCollider2D", "Move it in a [Simulate] method with MovePosition on a kinematic PurrRigidbody2D instead")));
    lift_prefab(root, (lift){.collider = A_CONTROLLER(103, 100), .player = AN_ANIMATOR});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Up moves its CharacterController", "Move it in a [Simulate] method with the CharacterController's Move instead")));
    clip_file(root, "Up", UP_GUID, (clip){.moves = UP(""), .legacy = true});
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATION(CLIP(UP_GUID), " []")});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animation whose clip Up moves its BoxCollider", MOVE_IT)));
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATION(NONE, "\n  - " NONE "\n  - " CLIP(UP_GUID))});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animation whose clip Up moves its BoxCollider", MOVE_IT)));
    // A character that stands under it isn't what to move
    lift_prefab(root, (lift){.player = AN_ANIMATION(CLIP(UP_GUID), " []"), .panel = A_CONTROLLER(203, 200)});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animation whose clip Up moves the CharacterController of Panel", MOVE("Lift"))));
    free(root);
}

// Lift's script, Door, a simulated class: its facts have `more` among what it needs, and `next`, a field of that kind and
// shape
static void door_class_with(const char *root, const char *kind, const char *shape, const char *more)
{
    char text[1024];
    snprintf(text, sizeof text,
             "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Door\", \"class\": \"Door\", \"file\": \"Assets/Door.cs\", \"line\": 4, "
             "\"fields\": [{\"name\": \"next\", \"key\": \"next\", \"kind\": %s, \"serialized\": true, \"shape\": 0}], "
             "\"requires\": [%s], \"methods\": [], \"commands\": []}], \"shapes\": [%s], \"enums\": []}\n", kind, more, shape);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, text);
    meta(root, "Door.cs", DOOR_GUID);
}
// ...`next` with an object
static void door_class(const char *root, const char *more)
{
    door_class_with(root, "\"state\"", "{\"form\": \"entity\", \"type\": \"Entity\"}", more);
}
#define A_DOOR(next) \
    "--- !u!114 &105\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " DOOR_GUID ", type: 3}\n  next: " next "\n"

// A clip that turns an object on or off, or a collider, or changes one, is said at the clip, once: none of that is the match's
PURR_TEST(unity_what_a_clip_sets_is_said_at_the_clip)
{
#define PANEL_ACTIVE(from, to) A_SET("Panel", "1", "m_IsActive", from, to)
#define PANEL_BOX(attribute, from, to) A_SET("Panel", "65", attribute, from, to)
#define DOOR_SET(attribute, from, to) A_SET_OF("", "114", "{fileID: 11500000, guid: " DOOR_GUID ", type: 3}", attribute, from, to)
#define UP_SAYS(what, write) "Assets/Up.anim: warning: Up " what ", which does nothing in the match. " write " in a [Simulate] method instead\n"
    char *root = scratch("sets");
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    door_class(root, "");
    static const struct {
        const char *sets;
        bool off; // Panel is saved off
        const char *said;
    } cases[] = {
        {PANEL_ACTIVE("0", "1"), true, UP_SAYS("turns Panel on and off", "Turn it on and off")},
        {PANEL_ACTIVE("1", "0"), false, UP_SAYS("turns Panel on and off", "Turn it on and off")},
        {PANEL_ACTIVE("1", "1"), true, UP_SAYS("turns Panel on", "Turn it on")},
        {PANEL_ACTIVE("0", "0"), false, UP_SAYS("turns Panel off", "Turn it off")},
        {PANEL_BOX("m_Enabled", "0", "1"), false, UP_SAYS("turns Panel's BoxCollider on and off", "Turn it on and off")},
        {PANEL_BOX("m_Size.x", "1", "3"), false, UP_SAYS("changes the Size of Panel's BoxCollider", "Set it")},
        {PANEL_BOX("m_IsTrigger", "1", "1"), false, UP_SAYS("changes the Is Trigger of Panel's BoxCollider", "Set it")},
        {PANEL_BOX("m_Size.x", "1", "3") PANEL_BOX("m_Size.y", "1", "3") PANEL_BOX("m_Center.y", "0", "1"), false,
         UP_SAYS("changes the Size and Center of Panel's BoxCollider", "Set them")},
        {DOOR_SET("m_Enabled", "0", "1"), false, UP_SAYS("turns Lift's Door on and off", "Turn it on and off")},
        {DOOR_SET("next", "0", "1"), false, UP_SAYS("changes the Next of Lift's Door", "Set it")},
        {PANEL_ACTIVE("0", "1") DOOR_SET("m_Enabled", "0", "1"), false, UP_SAYS("turns Panel and 1 more on and off", "Turn them on and off")},
        {PANEL_BOX("m_Size.x", "1", "3") PANEL_ACTIVE("0", "1"), false, UP_SAYS("turns Panel on and off and changes the Size of Panel's BoxCollider", "Do it")},
        // Nothing: as they're saved, what the match hasn't, and a field that isn't the class's
        {PANEL_ACTIVE("1", "1") PANEL_BOX("m_Enabled", "1", "1") PANEL_BOX("m_Size.x", "1", "1") DOOR_SET("m_Enabled", "1", "1"), false, ""},
        {PANEL_ACTIVE("0", "0"), true, ""},
        {A_SET("Panel/Lamp", "1", "m_IsActive", "0", "1") A_SET("Panel", "135", "m_Radius", "0", "1") DOOR_SET("glow", "0", "1"), false, ""},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        clip_file(root, "Up", UP_GUID, (clip){.sets = cases[i].sets});
        lift_prefab(root, (lift){.player = AN_ANIMATOR, .more = A_DOOR(NONE), .panel = A_BOX(203, 200), .panel_off = cases[i].off});
        PURR_CHECK(bakes_saying(root, cases[i].said));
    }
    // An Animation's clip too, and each clip by itself, beside what one moves
    clip_file(root, "Up", UP_GUID, (clip){.moves = UP("Panel"), .sets = PANEL_ACTIVE("0", "1"), .legacy = true});
    clip_file(root, "Down", STILL_GUID, (clip){.sets = PANEL_ACTIVE("0", "0"), .legacy = true});
    lift_prefab(root, (lift){.player = AN_ANIMATION(CLIP(UP_GUID), "\n  - " CLIP(STILL_GUID) "\n  - " CLIP(UP_GUID)), .panel = A_BOX_2D(203, 200)});
    PURR_CHECK(bakes_saying(root, UP_SAYS("turns Panel on and off", "Turn it on and off")
                                  LIFT_SAYS("an Animation whose clip Up moves the BoxCollider2D of Panel", "Move it in a [Simulate] method with MovePosition on a kinematic PurrRigidbody2D instead")
                                  "Assets/Down.anim: warning: Down turns Panel off, which does nothing in the match. Turn it off in a [Simulate] method instead\n"));
    // Looks alone, which Unity turns on and off on the screen, and Unity's own physics
    clip_file(root, "Up", UP_GUID, (clip){.sets = PANEL_ACTIVE("0", "1")});
    lift_prefab(root, (lift){.player = AN_ANIMATOR, .collider = A_BOX(103, 100)});
    PURR_CHECK(bakes_saying(root, ""));
    lift_prefab(root, (lift){.player = AN_ANIMATOR, .panel = A_BOX(203, 200), .more = "--- !u!54 &105\nRigidbody:\n  m_GameObject: {fileID: 100}\n  m_IsKinematic: 1\n"});
    PURR_CHECK(bakes_saying(root, ""));
#undef PANEL_ACTIVE
#undef PANEL_BOX
#undef DOOR_SET
#undef UP_SAYS
    free(root);
}

// A door that opens by a clip, for its looks, and whose class turns its collider off meanwhile: that is how it's opened in
// the match
PURR_TEST(unity_a_collider_its_class_turns_off_is_not_said)
{
    char *root = scratch("door");
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    const char *const named[] = {"BoxCollider", "BoxCollider2D", "CharacterController"};
    const char *const colliders[] = {A_BOX(103, 100), A_BOX_2D(103, 100), A_CONTROLLER(103, 100)};
    const char *const switches[] = {"], \"switchesColliders\": true, \"commands\": [", "\"Box2D.CollisionFilter\"", "], \"switchesController\": true, \"commands\": ["};
    for (int i = 0; i < 3; i++) {
        char what[128];
        snprintf(what, sizeof what, "an Animator whose clip Up moves its %s, ", named[i]);
        lift_prefab(root, (lift){.collider = colliders[i], .player = AN_ANIMATOR, .more = A_DOOR(NONE)});
        door_class(root, "");
        PURR_CHECK(bakes_with(root, what));
        door_class(root, switches[i]);
        PURR_CHECK(bakes_saying(root, ""));
    }
    free(root);
}

// A clip moves an object by its path, and what is under it goes along; it can turn one and size one too, and one that
// keeps an object in another place than the scene's takes it there
PURR_TEST(unity_a_collider_an_animator_takes_along_turns_or_sizes_is_said)
{
    char *root = scratch("along");
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    lift_prefab(root, (lift){.player = AN_ANIMATOR, .panel = A_BOX(203, 200)});
    static const struct {
        clip c;
        const char *said;
    } cases[] = {
        {{.moves = UP("")}, LIFT_SAYS("an Animator whose clip Up moves the BoxCollider of Panel", MOVE("Lift"))},
        {{.moves = UP("Panel")}, LIFT_SAYS("an Animator whose clip Up moves the BoxCollider of Panel", MOVE_IT)},
        {{.moves = KEPT_AT("Panel", "x: 0, y: 2, z: 0")}, LIFT_SAYS("an Animator whose clip Up moves the BoxCollider of Panel", MOVE_IT)},
        {{.turns = TURNED("Panel", "x: 0, y: 0, z")}, LIFT_SAYS("an Animator whose clip Up turns the BoxCollider of Panel", TURN_IT)},
        {{.angles = ROUND("Panel", "x: 0, z: 0, y")}, LIFT_SAYS("an Animator whose clip Up turns the BoxCollider of Panel", TURN_IT)},
        {{.angles = KEPT_AT("Panel", "x: 0, y: 90, z: 0")}, LIFT_SAYS("an Animator whose clip Up turns the BoxCollider of Panel", TURN_IT)},
        {{.sizes = KEPT_AT("", "x: 2, y: 1, z: 1")}, LIFT_SAYS("an Animator whose clip Up resizes the BoxCollider of Panel", SIZE("Lift's"))},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        clip_file(root, "Up", UP_GUID, cases[i].c);
        PURR_CHECK(bakes_saying(root, cases[i].said));
    }
    free(root);
}

// An Animator with an Avatar can be made the match's, which then plays its clips: its own object goes along by root motion
PURR_TEST(unity_a_collider_an_animator_with_an_avatar_moves_is_said)
{
#define PLAY_IT "To play it there too, replace the Animator with a PurrAnimator (right-click > Make Simulated)"
    char *root = scratch("avatar");
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR_WITH("1", ASSET("9000000", STILL_GUID), ASSET("9100000", PLAYS_GUID), "0")});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Up moves its BoxCollider", PLAY_IT " with Apply Root Motion on")));
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR_WITH("1", ASSET("9000000", STILL_GUID), ASSET("9100000", PLAYS_GUID), "1")});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Up moves its BoxCollider", PLAY_IT)));
    clip_file(root, "Up", UP_GUID, (clip){.sizes = KEPT_AT("", "x: 2, y: 2, z: 2")});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Up resizes its BoxCollider", SIZE_IT)));
    clip_file(root, "Up", UP_GUID, (clip){.moves = UP("Panel")});
    lift_prefab(root, (lift){.player = AN_ANIMATOR_WITH("1", ASSET("9000000", STILL_GUID), ASSET("9100000", PLAYS_GUID), "0"), .panel = A_BOX(203, 200)});
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Up moves the BoxCollider of Panel", PLAY_IT)));
#undef PLAY_IT
    free(root);
}

// Nothing is said of a clip that leaves every collider as it is, nor where nothing plays one that doesn't
PURR_TEST(unity_a_collider_an_animator_leaves_alone_is_not_said)
{
    char *root = scratch("silent");
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    // A lamp under the lift, and the lift where it is: a place, a turn (its angles one whole turn on) and a size
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR});
    static const clip still[] = {
        {.moves = UP("Panel")},
        {.moves = UP("Panel/Lamp")}, // (no object has that path)
        {.moves = KEPT_AT("", "x: 0, y: 0, z: 0"), .angles = KEPT_AT("", "x: 0, y: 360, z: 0"), .sizes = KEPT_AT("", "x: 1, y: 1, z: 1")},
        {.angles = A_CURVE_ORDERED("", "2", A_KEY("0", "x: 10, y: 20, z: 30"))}, // (angles not in the Inspector's order: not read)
        {.legacy = true, .moves = UP("")}, // Unity plays it in an Animation alone
        {0},
    };
    for (size_t i = 0; i < sizeof still / sizeof still[0]; i++) {
        clip_file(root, "Up", UP_GUID, still[i]);
        PURR_CHECK(bakes_saying(root, ""));
    }
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP));
    static const lift alone[] = {
        {.collider = A_BOX(103, 100), .player = AN_ANIMATOR_WITH("0", NONE, ASSET("9100000", PLAYS_GUID), "0")}, // Unticked
        {.collider = A_BOX(103, 100), .player = AN_ANIMATOR_WITH("1", NONE, NONE, "0")},
        {.collider = A_BOX(103, 100), .player = AN_ANIMATOR_WITH("1", NONE, ASSET("9100000", OTHER_GUID), "0")}, // (a controller the project hasn't)
        {.collider = A_BOX(103, 100), .player = AN_ANIMATION(CLIP(UP_GUID), " []")}, // Unity has an Animation play legacy clips alone
        {.player = AN_ANIMATOR},
        {.player = AN_ANIMATOR, .panel = A_BOX(203, 200), .panel_off = true},
        {.collider = A_BOX(103, 100), .player = AN_ANIMATOR, .off = true},
        {.collider = A_BOX(103, 100), .player = AN_ANIMATOR, .more = "--- !u!54 &105\nRigidbody:\n  m_GameObject: {fileID: 100}\n  m_IsKinematic: 1\n"}, // Unity's own physics
    };
    for (size_t i = 0; i < sizeof alone / sizeof alone[0]; i++) {
        lift_prefab(root, alone[i]);
        PURR_CHECK(bakes_saying(root, ""));
    }
    free(root);
}

// A ball that turns about its middle is where it was, and so is an upright capsule that turns about itself
PURR_TEST(unity_a_round_collider_an_animator_turns_is_not_said)
{
    char *root = scratch("round");
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    static const struct {
        const char *collider;
        clip c;
        const char *said;
    } cases[] = {
        {A_SPHERE(103, 100, "x: 0, y: 0, z: 0"), {.angles = ROUND("", "x: 0, y: 0, z")}, ""},
        {A_SPHERE(103, 100, "x: 0, y: 1, z: 0"), {.angles = ROUND("", "x: 0, z: 0, y")}, ""},
        {A_SPHERE(103, 100, "x: 0, y: 1, z: 0"), {.angles = ROUND("", "x: 0, y: 0, z")}, LIFT_SAYS("an Animator whose clip Up turns its SphereCollider", TURN_IT)},
        {A_SPHERE(103, 100, "x: 1, y: 0, z: 0"), {.angles = ROUND("", "x: 0, z: 0, y")}, LIFT_SAYS("an Animator whose clip Up turns its SphereCollider", TURN_IT)},
        {A_CAPSULE(103, 100, "1"), {.turns = TURNED("", "x: 0, z: 0, y")}, ""},
        {A_CAPSULE(103, 100, "1"), {.turns = TURNED("", "y: 0, z: 0, x")}, LIFT_SAYS("an Animator whose clip Up turns its CapsuleCollider", TURN_IT)},
        {A_CAPSULE(103, 100, "0"), {.turns = TURNED("", "x: 0, z: 0, y")}, LIFT_SAYS("an Animator whose clip Up turns its CapsuleCollider", TURN_IT)},
        {A_CIRCLE(103, 100, "x: 0, y: 0"), {.angles = ROUND("", "x: 0, y: 0, z")}, ""},
        {A_CIRCLE(103, 100, "x: 1, y: 0"), {.angles = ROUND("", "x: 0, y: 0, z")},
         LIFT_SAYS("an Animator whose clip Up turns its CircleCollider2D", "Turn it in a [Simulate] method with MoveRotation on a kinematic PurrRigidbody2D instead")},
        {A_CONTROLLER(103, 100), {.turns = TURNED("", "x: 0, z: 0, y")}, ""}, // (it never turns)
        {A_SPHERE(103, 100, "x: 0, y: 0, z: 0"), {.moves = UP("")}, LIFT_SAYS("an Animator whose clip Up moves its SphereCollider", MOVE_IT)},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        clip_file(root, "Up", UP_GUID, cases[i].c);
        lift_prefab(root, (lift){.collider = cases[i].collider, .player = AN_ANIMATOR});
        PURR_CHECK(bakes_saying(root, cases[i].said));
    }
    free(root);
}

// With Apply Root Motion a clip that keeps the animator's own object in one place takes it nowhere, while one that goes
// up still takes it along
PURR_TEST(unity_a_collider_an_animator_steps_with_is_said_where_it_goes)
{
    char *root = scratch("steps");
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    for (int steps = 0; steps < 2; steps++) {
        lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = steps ? AN_ANIMATOR_WITH("1", NONE, ASSET("9100000", PLAYS_GUID), "1") : AN_ANIMATOR});
        clip_file(root, "Up", UP_GUID, (clip){.moves = KEPT_AT("", "x: 0, y: 2, z: 0")});
        PURR_CHECK(bakes_saying(root, steps ? "" : LIFT_SAYS_UP));
        clip_file(root, "Up", UP_GUID, MOVES_UP);
        PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP));
    }
    free(root);
}

// What a controller plays: a clip a blend tree has, one in its own file, and an override controller's in another's place
PURR_TEST(unity_every_clip_a_controller_plays_is_looked_at)
{
    char *root = scratch("plays");
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR});
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    clip_file(root, "Still", STILL_GUID, (clip){.moves = UP("Panel")});
    controller_file(root, "Plays", PLAYS_GUID, "{fileID: 206}",
                    "--- !u!206 &206\nBlendTree:\n  m_Childs:\n  - serializedVersion: 2\n    m_Motion: " CLIP(STILL_GUID) "\n    m_Threshold: 0\n"
                    "  - serializedVersion: 2\n    m_Motion: {fileID: 207}\n    m_Threshold: 1\n"
                    "--- !u!206 &207\nBlendTree:\n  m_Childs:\n  - serializedVersion: 2\n    m_Motion: " CLIP(UP_GUID) "\n    m_Threshold: 0\n");
    PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP));
    char inside[4096];
    clip_lines(inside, sizeof inside, "7400002", "Rise", MOVES_UP);
    controller_file(root, "Plays", PLAYS_GUID, "{fileID: 7400002}", inside);
    PURR_CHECK(bakes_saying(root, LIFT_SAYS("an Animator whose clip Rise moves its BoxCollider", MOVE_IT)));
    // Other plays Up in Still's place, or Still in Up's; one it names none for stays
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR_WITH("1", NONE, ASSET("22100000", OTHER_GUID), "0")});
#define OVERRIDES(was, now)                                                                                            \
    YAML_HEAD "--- !u!221 &22100000\nAnimatorOverrideController:\n  m_Name: Other\n  m_Controller: " ASSET("9100000", PLAYS_GUID) "\n" \
              "  m_Clips:\n  - m_OriginalClip: " was "\n    m_OverrideClip: " now "\n"
    meta(root, "Other.overrideController", OTHER_GUID);
    controller_file(root, "Plays", PLAYS_GUID, CLIP(STILL_GUID), "");
    put(root, "Assets/Other.overrideController", OVERRIDES(CLIP(STILL_GUID), CLIP(UP_GUID)));
    PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP));
    put(root, "Assets/Other.overrideController", OVERRIDES(CLIP(STILL_GUID), NONE));
    PURR_CHECK(bakes_saying(root, ""));
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP));
    put(root, "Assets/Other.overrideController", OVERRIDES(CLIP(UP_GUID), CLIP(STILL_GUID)));
    PURR_CHECK(bakes_saying(root, ""));
#undef OVERRIDES
    free(root);
}

// A file that isn't there, or that isn't text, is left alone: the build goes on, and says nothing
PURR_TEST(unity_a_clip_the_build_cannot_read_is_left_alone)
{
    char *root = scratch("unread");
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR});
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    PURR_CHECK(bakes_saying(root, ""));
    put(root, "Assets/Up.anim", "\x01\x02 not text");
    meta(root, "Up.anim", UP_GUID);
    PURR_CHECK(bakes_saying(root, ""));
    put(root, "Assets/Up.anim", "");
    PURR_CHECK(bakes_saying(root, ""));
    put(root, "Assets/Up.anim", YAML_HEAD "--- !u!74 &7400000\nAnimationClip:\n  m_Name: Up\n  m_PositionCurves:\n  - curve\n  - curve:\n      m_Curve: 3\n    path: \n");
    PURR_CHECK(bakes_saying(root, ""));
    free(root);
}

// A clip in a model's file is one Unity alone can read. The project's other files aren't gone through to find it
PURR_TEST(unity_a_clip_in_a_model_is_not_looked_for)
{
    char *root = scratch("model"), *assets = path_join(root, "Assets");
    static char said[8192];
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    put(root, "Assets/Up.fbx", "Kaydara FBX Binary");
    meta(root, "Up.fbx", UP_GUID);
    static const char *const others[] = {"Rock.fbx", "Rock.mat", "Rock.asset", "Rock.physicMaterial"};
    for (int i = 0; i < 4; i++) {
        char guid[33];
        snprintf(guid, sizeof guid, "7e57000000000000000000000000005%d", i);
        meta(root, others[i], guid);
    }
    int opened[2];
    for (int animated = 0; animated < 2; animated++) {
        unity_sources s = {0};
        lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = animated ? AN_ANIMATOR : NULL});
        PURR_CHECK(bake_saying(assets, &s, said, sizeof said) && !said[0]);
        opened[animated] = s.indexed_metas;
        unity_sources_free(&s);
    }
    PURR_CHECK(opened[1] == opened[0] + 1); // (the controller's)
    free(assets);
    free(root);
}

// A field that was an Animator once and is an object now, in a file not saved since: Unity takes nothing from it, and it's
// said as one of any other component the bake doesn't read is, in the file itself or on a prefab's root
PURR_TEST(unity_a_field_left_from_an_animator_is_said_as_before)
{
    char *root = scratch("field"), *assets = path_join(root, "Assets");
    static char said[2][8192];
    static const char *const left[] = {AN_ANIMATOR_WITH("1", NONE, NONE, "0"), "--- !u!108 &104\nLight:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"};
    door_class(root, "");
    for (int i = 0; i < 2; i++) {
        unity_sources s = {0};
        lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = left[i], .more = A_DOOR("{fileID: 104}")});
        PURR_CHECK(!bake_saying(assets, &s, said[i], sizeof said[i]));
        unity_sources_free(&s);
    }
    PURR_CHECK(strstr(said[0], "error") != NULL);
    PURR_CHECK(strcmp(said[0], said[1]) == 0);
    door_class_with(root, "\"prefab\", \"spawned\": {\"file\": \"Assets/Door.cs\", \"line\": 9}", "{\"form\": \"prefab\", \"type\": \"Prefab\"}", "");
    put(root, "Assets/Deck.prefab", YAML_HEAD AN_OBJECT(1, "Deck", "1", A_COMPONENT(105), " []", "0") A_DOOR(ASSET("104", LIFT_GUID)));
    meta(root, "Deck.prefab", DECK_GUID);
    for (int i = 0; i < 2; i++) {
        unity_sources s = {0};
        lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = left[i], .more = A_DOOR(NONE)});
        PURR_CHECK(!bake_saying(assets, &s, said[i], sizeof said[i]));
        PURR_CHECK(strstr(said[i], "Door.next is set to an object inside the prefab Assets/Lift.prefab") != NULL);
        unity_sources_free(&s);
    }
    free(assets);
    free(root);
}

// Yard, a scene of five of the prefab: One as it is; Two whose controller is another; Three with none; Four with its
// Animator unticked; and Five with a box on Panel
static void yard_scene(const char *root)
{
#define AN_INSTANCE(id, changes)                                                                                       \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:"  \
    changes "\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " LIFT_GUID ", type: 3}\n"
#define A_CHANGE(of, path, value, reference)                                                                           \
    "\n    - target: {fileID: " #of ", guid: " LIFT_GUID ", type: 3}\n"                                                \
    "      propertyPath: " path "\n      value: " value "\n      objectReference: " reference
#define A_NAME(name) A_CHANGE(100, "m_Name", name, NONE)
    put(root, "Assets/Yard.unity", YAML_HEAD
        AN_INSTANCE(700, A_NAME("One") A_CHANGE(104, "m_CullingMode", "1", NONE))
        AN_INSTANCE(800, A_NAME("Two") A_CHANGE(104, "m_Controller", "", ASSET("9100000", OTHER_GUID)))
        AN_INSTANCE(900, A_NAME("Three") A_CHANGE(104, "m_Controller", "", NONE))
        AN_INSTANCE(1000, A_NAME("Four") A_CHANGE(104, "m_Enabled", "0", NONE))
        AN_INSTANCE(1100, A_NAME("Five"))
        "--- !u!1 &1101 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 200, guid: " LIFT_GUID ", type: 3}\n"
        "  m_PrefabInstance: {fileID: 1100}\n  m_PrefabAsset: {fileID: 0}\n" A_BOX(1102, 1101)
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 700}\n  - {fileID: 800}\n"
        "  - {fileID: 900}\n  - {fileID: 1000}\n  - {fileID: 1100}\n");
#undef A_NAME
#undef A_CHANGE
#undef AN_INSTANCE
    meta(root, "Yard.unity", YARD_GUID);
}

// What the prefab has moves a collider in each scene it's in, and is said once, at the prefab. A scene says what it
// changes: another controller, or a collider where the prefab has none
PURR_TEST(unity_a_collider_an_animator_moves_is_said_where_it_is_made_so)
{
    char *root = scratch("scene");
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    clip_file(root, "Still", STILL_GUID, (clip){.angles = ROUND("Panel", "x: 0, z: 0, y"), .sizes = KEPT_AT("", "x: 2, y: 2, z: 2")});
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    controller_file(root, "Other", OTHER_GUID, CLIP(STILL_GUID), "");
    lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = AN_ANIMATOR});
    yard_scene(root);
    PURR_CHECK(bakes_saying(root, LIFT_SAYS_UP YARD_SAYS("Two", "an Animator whose clip Still resizes its BoxCollider", SIZE_IT)
                                      YARD_SAYS("Five", "an Animator whose clip Up moves the BoxCollider of Panel", MOVE("Five"))));
    free(root);
}

// An animator of one prefab's with a collider of another's put under it: neither prefab has both, so the file that puts
// them together says it, a prefab here, and not a scene with one of that prefab
PURR_TEST(unity_a_collider_put_under_another_prefabs_animator_is_said_where_it_is_put)
{
    char *root = scratch("joined");
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    lift_prefab(root, (lift){.player = AN_ANIMATOR});
    put(root, "Assets/Floor.prefab", YAML_HEAD AN_OBJECT(3, "Floor", "1", A_COMPONENT(303), " []", "0") A_BOX(303, 300));
    meta(root, "Floor.prefab", FLOOR_GUID);
    PURR_CHECK(bakes_saying(root, ""));
#define AN_INSTANCE(id, father, guid)                                                                                  \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: " #father "}\n"         \
    "    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " guid ", type: 3}\n"
#define ITS_TRANSFORM(id, of, guid, instance)                                                                          \
    "--- !u!4 &" #id " stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: " #of ", guid: " guid ", type: 3}\n" \
    "  m_PrefabInstance: {fileID: " #instance "}\n  m_PrefabAsset: {fileID: 0}\n"
    put(root, "Assets/Deck.prefab", YAML_HEAD AN_OBJECT(5, "Deck", "1", "", "\n  - {fileID: 602}", "0")
        AN_INSTANCE(601, 501, LIFT_GUID) ITS_TRANSFORM(602, 101, LIFT_GUID, 601) AN_INSTANCE(603, 602, FLOOR_GUID));
    meta(root, "Deck.prefab", DECK_GUID);
    put(root, "Assets/Yard.unity", YAML_HEAD AN_INSTANCE(700, 0, DECK_GUID)
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 700}\n");
    meta(root, "Yard.unity", YARD_GUID);
#undef ITS_TRANSFORM
#undef AN_INSTANCE
    PURR_CHECK(bakes_saying(root, SAYS("Assets/Deck.prefab", "Lift (\"Lift\")", "an Animator whose clip Up moves the BoxCollider of Floor", MOVE("Lift"))));
    free(root);
}

// The warning alone: every file the bake writes is the same, byte for byte, as with an Animator that plays nothing, and as
// with none
PURR_TEST(unity_what_an_animator_moves_is_baked_as_before)
{
    char *root = scratch("same");
    char *assets = path_join(root, "Assets");
    static char said[8192];
    clip_file(root, "Up", UP_GUID, MOVES_UP);
    clip_file(root, "Still", STILL_GUID, MOVES_UP);
    controller_file(root, "Plays", PLAYS_GUID, CLIP(UP_GUID), "");
    controller_file(root, "Other", OTHER_GUID, CLIP(STILL_GUID), "");
    yard_scene(root);
    static const char *const players[] = {AN_ANIMATOR, AN_ANIMATOR_WITH("1", NONE, NONE, "0"), NULL};
    unity_sources baked[3] = {0};
    for (int i = 0; i < 3; i++) {
        lift_prefab(root, (lift){.collider = A_BOX(103, 100), .player = players[i], .panel = A_BOX(203, 200)});
        PURR_REQUIRE(bake_saying(assets, &baked[i], said, sizeof said));
        PURR_CHECK((strstr(said, LIFT_SAYS_UP) != NULL) == (i == 0) && (said[0] == '\0') == (i == 2));
    }
    for (int i = 1; i < 3; i++) {
        PURR_CHECK(baked[0].count == baked[i].count && strcmp(baked[0].map, baked[i].map) == 0);
        for (int k = 0; k < baked[0].count; k++) {
            const char *other = text_of(&baked[i], baked[0].items[k].path);
            PURR_CHECK(other && strcmp(baked[0].items[k].text, other) == 0);
        }
    }
    PURR_CHECK(strstr(text_of(&baked[0], "Assets/Lift.prefab"), "Box3D.") != NULL);
    for (int i = 0; i < 3; i++) unity_sources_free(&baked[i]);
    free(assets);
    free(root);
}
