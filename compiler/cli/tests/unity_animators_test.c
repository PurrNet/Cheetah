// The package's PurrAnimator as the match's animator (unity_animators.inc): what the bake
// writes of one whose controller the editor exported on its avatar, the exports it puts in the game's source once each,
// the system that sends a clip's event as the game's; what it says of each it leaves out and why, of an export older
// than what it was exported from, and in a player's build; the pairs it lists for the editor to export; and the names
// the game's code uses, and its clips' Functions, held to the controller.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup, utime's time_t
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"
#include "unity_twin_yaml.h"

#ifdef _WIN32
#include <io.h>
#include <sys/utime.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#define test_utime _utime
#define test_utimbuf _utimbuf
#else
#include <unistd.h>
#include <utime.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#define test_utime utime
#define test_utimbuf utimbuf
#endif

#define SCRATCH PURR_UNITY_SCRATCH "_animators"
#define EXPORTS SCRATCH "/Library/Purr/animators/"
#define CONTROLLER "a41e0000000000000000000000000001" // Fighter.controller: exported
#define AVATAR "a41e0000000000000000000000000002"     // Fighter.fbx, whose avatar the clips are sampled on
#define JAB "a41e0000000000000000000000000003"        // Jab.anim: HitboxOn at a quarter second
#define WALK "a41e0000000000000000000000000004"       // Walk.anim: root motion, and Step
#define OTHER "a41e0000000000000000000000000005"      // Other.fbx: an avatar nothing was exported on
#define AGED "a41e0000000000000000000000000006"       // Aged.controller: exported before it last changed
#define BRAWLER "a41e0000000000000000000000000007"    // Brawler.cs: a simulated class on Fighter
#define PAIR CONTROLLER "_9100000_" AVATAR "_9000000"
#define AGED_PAIR AGED "_9100000_" AVATAR "_9000000"
#define JAB_CLIP JAB "_7400000_" AVATAR "_9000000"
#define WALK_CLIP WALK "_7400000_" AVATAR "_9000000"
#define EXPORTED "PURRANIM 7 0123456789abcdef0123456789abcdef\n" // The first line of a pair's .txt
#define TO(id, guid, type) "{fileID: " #id ", guid: " guid ", type: " #type "}"

// A root GameObject of the scene, `id` its number (its documents id00, id01, ...); its PurrAnimator, and a script
#define OBJECT(id, name) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
#define ANIMATOR(id, enabled, controller, avatar, root) \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: " enabled "\n" \
    "  m_Script: {fileID: 11500000, guid: " PURR_ANIMATOR_GUID ", type: 3}\n  m_Controller: " controller "\n" \
    "  m_Avatar: " avatar "\n  m_ApplyRootMotion: " root "\n"
#define FIGHTER_CONTROLLER TO(9100000, CONTROLLER, 2)
#define FIGHTER_AVATAR TO(9000000, AVATAR, 3)
#define SCRIPT(id, guid) \
    "--- !u!114 &" #id "03\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n"

static const char *const arena[] = {
    // Carried: twice on one pair, its clips declared once; the first with root motion and a class of the game's
    OBJECT(10, "Fighter") ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") SCRIPT(10, BRAWLER),
    OBJECT(11, "Twin") ANIMATOR(11, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    // Carried from an export older than its controller: said
    OBJECT(12, "Aged") ANIMATOR(12, "1", TO(9100000, AGED, 2), FIGHTER_AVATAR, "0"),
    // Left out, each said
    OBJECT(13, "Fresh") ANIMATOR(13, "1", FIGHTER_CONTROLLER, TO(9000000, OTHER, 3), "0"),
    OBJECT(14, "Empty") ANIMATOR(14, "1", "{fileID: 0}", FIGHTER_AVATAR, "0"),
    OBJECT(15, "Faceless") ANIMATOR(15, "1", FIGHTER_CONTROLLER, "{fileID: 0}", "0"),
    OBJECT(16, "Inline") ANIMATOR(16, "1", "{fileID: 9100000}", FIGHTER_AVATAR, "0"),
    OBJECT(17, "Masked") ANIMATOR(17, "1", FIGHTER_CONTROLLER, "{fileID: 9000000}", "0"),
    OBJECT(18, "Off") ANIMATOR(18, "0", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NULL,
};

// The controller as the editor exports it: Speed and Punch, Walk and Jab in Base Layer, Wave in Upper Body
static const char controller_export[] =
    "{\n  \"name\": \"K_%s\", \"called\": \"Assets/Fighter.controller\",\n"
    "  \"parameters\": [{ \"name\": \"Speed\", \"kind\": \"Float\" }, { \"name\": \"%s\", \"kind\": \"Trigger\" }],\n"
    "  \"layers\": [{ \"name\": \"Base Layer\", \"machine\": 0 }, { \"name\": \"Upper Body\", \"weight\": 0, \"machine\": 1 }],\n"
    "  \"machines\": [{ \"defaultState\": 0 }, { \"defaultState\": 2 }],\n"
    "  \"states\": [{ \"name\": \"Walk\", \"path\": \"Base Layer.Walk\", \"machine\": 0, \"motion\": 0 },\n"
    "    { \"name\": \"Jab\", \"path\": \"Base Layer.Jab\", \"machine\": 0, \"motion\": 1 },\n"
    "    { \"name\": \"Wave\", \"path\": \"Upper Body.Wave\", \"machine\": 1, \"motion\": 1 }],\n"
    "  \"motions\": [{ \"clip\": \"C_" WALK_CLIP "\" }, { \"clip\": \"C_" JAB_CLIP "\" }],\n"
    "  \"bones\": [{ \"name\": \"Root\" }, { \"name\": \"Root/Hand\", \"parent\": 0, \"position\": [0, 1, 0] }]\n}\n";

static const char jab_export[] =
    "{ \"name\": \"C_" JAB_CLIP "\", \"called\": \"Jab\", \"file\": \"animators/" JAB_CLIP ".clip\", \"length\": 0.5, \"frames\": 3,\n"
    "  \"events\": [{ \"time\": 0.25, \"function\": \"HitboxOn\", \"float\": 0.3, \"string\": \"Root/Hand\" }] }\n";

static const char walk_export[] =
    "{ \"name\": \"C_" WALK_CLIP "\", \"called\": \"Walk\", \"file\": \"animators/" WALK_CLIP ".clip\", \"length\": 1, \"loop\": true,\n"
    "  \"frames\": 61, \"rooted\": true, \"events\": [{ \"time\": 0.5, \"function\": \"Step\" }, { \"time\": 0.75, \"function\": \"Wave\" }] }\n";

static bool has(const char *text, const char *part)
{
    if (text && strstr(text, part)) return true;
    printf("    no '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

static bool lacks(const char *text, const char *part)
{
    if (text && !strstr(text, part)) return true;
    printf("    '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

static int times(const char *text, const char *part)
{
    int n = 0;
    for (const char *at = text; at && (at = strstr(at, part)) != NULL; at += strlen(part)) n++;
    return n;
}

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

static void write_meta(const char *path, const char *guid)
{
    char meta[512], at[512];
    snprintf(at, sizeof at, "%s.meta", path);
    snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(at, meta);
}

static void write_asset(const char *name, const char *guid, const char *body)
{
    char path[512];
    snprintf(path, sizeof path, SCRATCH "/Assets/%s", name);
    sys_write_text(path, body);
    write_meta(path, guid);
}

static void write_scene(const char *name, const char *guid, const char *const *parts)
{
    static const char head[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    size_t size = sizeof head;
    for (int i = 0; parts[i]; i++) size += strlen(parts[i]);
    char *whole = malloc(size);
    if (!whole) abort();
    strcpy(whole, head);
    for (int i = 0; parts[i]; i++) strcat(whole, parts[i]);
    write_asset(name, guid, whole);
    free(whole);
}

static void write_export(const char *name, const char *ending, const char *text)
{
    char path[512];
    snprintf(path, sizeof path, EXPORTS "%s%s", name, ending);
    sys_write_text(path, text);
}

static void make_project(const char *facts)
{
    sys_remove_tree(SCRATCH);
    sys_mkdirs(SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    sys_mkdirs(SCRATCH "/" UNITY_CSHARP_FOLDER);
    write_asset("Fighter.controller", CONTROLLER, "%YAML 1.1\n");
    write_asset("Aged.controller", AGED, "%YAML 1.1\n");
    write_asset("Fighter.fbx", AVATAR, "Kaydara FBX Binary");
    write_asset("Other.fbx", OTHER, "Kaydara FBX Binary");
    write_asset("Jab.anim", JAB, "%YAML 1.1\n");
    write_asset("Walk.anim", WALK, "%YAML 1.1\n");
    write_asset("Brawler.cs", BRAWLER, "public class Brawler : SimulatedIdentity { }\n");
    char said[4096];
    snprintf(said, sizeof said, controller_export, PAIR, "Punch");
    write_export(PAIR, ".json", said);
    write_export(PAIR, ".txt", EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\n");
    snprintf(said, sizeof said, controller_export, AGED_PAIR, "Punch");
    write_export(AGED_PAIR, ".json", said);
    write_export(AGED_PAIR, ".txt", EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\n");
    write_export(JAB_CLIP, ".json", jab_export);
    write_export(JAB_CLIP, ".clip", "PURRCLIP");
    write_export(WALK_CLIP, ".json", walk_export);
    write_export(WALK_CLIP, ".clip", "PURRCLIP");
    // ...the aged one exported an hour before its controller was saved
    const int64_t saved = sys_mtime(SCRATCH "/Assets/Aged.controller");
    struct test_utimbuf before = {(time_t)(saved - 3600), (time_t)(saved - 3600)};
    test_utime(EXPORTS AGED_PAIR ".json", &before);
    sys_write_text(SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    write_scene("Arena.unity", "a41e0000000000000000000000000100", arena);
}

// The game's facts: Brawler, a class whose code uses `names`, and the structs its clips' events can be
#define FACTS(names, events) \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Brawler\", \"class\": \"Brawler\", " \
    "\"file\": \"Assets/Brawler.cs\", \"line\": 1, \"fields\": [], \"requires\": [], " \
    "\"methods\": [], \"commands\": []}], \"animator\": [" names "], \"clipEvents\": [" events "]}\n"
#define NAME(kind, name, type, layer, line) \
    "{\"class\": \"Brawler\", \"kind\": \"" kind "\", \"name\": \"" name "\", \"type\": " type ", \"layer\": " layer ", " \
    "\"at\": \"Assets/Brawler.cs:" line "\"}"
#define GOOD_NAMES NAME("parameter", "Punch", "\"Trigger\"", "-1", "5") ", " NAME("parameter", "Speed", "null", "-1", "6") ", " \
    NAME("state", "Jab", "null", "0", "7") ", " NAME("state", "Base Layer.Walk", "null", "-1", "8") ", " \
    NAME("state", "Wave", "null", "1", "9") ", " NAME("layer", "Upper Body", "null", "-1", "10") ", " \
    NAME("bone", "Root/Hand", "null", "-1", "11")
#define HITBOX "{\"function\": \"HitboxOn\", \"type\": \"Game.HitboxOn\", \"float\": \"radius\", \"int\": null, \"string\": \"bone\"}"
#define STEP "{\"function\": \"Step\", \"type\": \"Stepped\", \"float\": null, \"int\": null, \"string\": null}"
#define WAVE "{\"function\": \"Wave\", \"type\": \"Waved\", \"float\": null, \"int\": \"count\", \"string\": null}"

// `physics`: 0 no physics package, 1 Box3D, 2 Box3D and Box2D
static bool bake_saying(unity_sources *s, char *said, const size_t capacity, const int physics)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    const bool read = unity_assets_read(SCRATCH "/Assets", physics ? packages : NULL, physics, s);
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

// What the bake writes of each PurrAnimator, the exports it declares once each with the systems they need, and what it
// says of each it leaves out
PURR_TEST(unity_animators_carried_and_left_out)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    const char *text = text_of(&s, "Assets/Arena.unity");
    // The entity's Animated, playing the controller exported on its avatar, with its root motion
    PURR_CHECK(has(text, "entity Fighter // Fighter\n"));
    PURR_CHECK(has(text, "        Animator.Animated { controller = Animator.Controller.K_" PAIR ", applyRootMotion = true };\n"));
    PURR_CHECK(has(text, "        Animator.Animated { controller = Animator.Controller.K_" PAIR ", applyRootMotion = false };\n"));
    PURR_CHECK(has(text, "Animator.Animated { controller = Animator.Controller.K_" AGED_PAIR ", applyRootMotion = false };\n"));
    PURR_CHECK(has(said, "Aged (\"Aged\") has a PurrAnimator whose controller (Assets/Aged.controller), avatar or "
                         "clips changed since they were exported, so the match plays the old version. Build in the "
                         "editor to update it"));
    // Each left out is an entity with no Animated, and said with what to do
    PURR_CHECK(times(text, "Animator.Animated {") == 3);
    PURR_CHECK(has(text, "entity Fresh // Fresh\n") && has(text, "entity Off // Off\n"));
    PURR_CHECK(has(said, "Assets/Arena.unity: warning: Fresh (\"Fresh\") has a PurrAnimator whose controller "
                         "(Assets/Fighter.controller) the editor hasn't exported yet, so it's left out of this build. "
                         "Check the Avatar reference, especially after regenerating a model. "
                         "Fix any controller export warning in Unity and build in the editor"));
    PURR_CHECK(has(said, "Empty (\"Empty\") has a PurrAnimator with no Controller, so it's left out of the "
                         "simulation. Give it an Animator Controller or Animator Override Controller"));
    PURR_CHECK(has(said, "Faceless (\"Faceless\") has a PurrAnimator with no Avatar, so it's left out of the "
                         "simulation. On the model's Rig tab choose Generic or Humanoid, Create From This Model and Apply"));
    PURR_CHECK(has(said, "Inline (\"Inline\") has a PurrAnimator whose controller is saved inside the scene or prefab"));
    PURR_CHECK(has(said, "Masked (\"Masked\") has a PurrAnimator whose avatar is saved inside the scene or prefab"));
    PURR_CHECK(has(said, "Assign the Avatar from a separate model asset"));
    PURR_CHECK(lacks(said, "save the avatar as its own asset"));
    PURR_CHECK(has(said, "Omitted controller: Assets/Fighter.controller"));
    PURR_CHECK(has(said, "Off (\"Off\") has a PurrAnimator that is disabled in the Inspector, so it's left out of the "
                         "simulation. Enable it to play it in the match"));
    PURR_CHECK(lacks(said, "Fighter (") && lacks(said, "Twin (") && lacks(said, "error"));
    // Each pair the bake met, for the editor to export
    PURR_CHECK(has(s.meshes, CONTROLLER " 9100000 animator " AVATAR " 9000000\n"));
    PURR_CHECK(has(s.meshes, CONTROLLER " 9100000 animator " OTHER " 9000000\n"));
    PURR_CHECK(has(s.meshes, AGED " 9100000 animator " AVATAR " 9000000\n"));
    PURR_CHECK(lacks(s.meshes, "animator " AVATAR " 0") && lacks(s.meshes, " 0 animator"));
    // The exports, each once, under UnityEngine.Animators
    const char *declared = text_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(declared, "namespace UnityEngine.Animators\n{\ndata Animator.Controller K_" PAIR "\n{\n"));
    PURR_CHECK(times(declared, "data Animator.Controller K_" PAIR) == 1 && times(declared, "data Animator.Controller K_" AGED_PAIR) == 1);
    PURR_CHECK(times(declared, "data Animator.Clip C_" JAB_CLIP) == 1 && times(declared, "data Animator.Clip C_" WALK_CLIP) == 1);
    PURR_CHECK(has(declared, "asset List<byte> S_C_" JAB_CLIP " = \"animators/" JAB_CLIP ".clip\";\n"));
    // Each clip event sent as the game's event its Function names, by the kind the clip has for it
    PURR_CHECK(has(declared, "[After(Animator.AnimatorStages.Step)]\nsystem SendClipEvents(Animator.Animated a)\n{\n    foreach (var e in "
                             "a.fired)\n    {\n        switch (e.kind)\n        {\n"));
    PURR_CHECK(has(declared, "            case 377071061: this.Send(Game.HitboxOn { radius = e.floatParameter, bone = "
                             "e.clip.eventStrings[e.index] }); break;\n"));
    PURR_CHECK(has(declared, "            case -477409022: this.Send(Stepped { }); break;\n"));
    PURR_CHECK(has(declared, "            case 2050359991: this.Send(Waved { count = e.intParameter }); break;\n"));
    PURR_CHECK(has(declared, "\n}\n"));
    unity_sources_free(&s);
}

// A player's build plays every animator exported: one that isn't is an error, with what to do
PURR_TEST(unity_animators_a_players_build_has_them_exported)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(true);
    const bool read = bake_saying(&s, said, sizeof said, false);
    unity_assets_set_meshes(false);
    PURR_CHECK(!read);
    PURR_CHECK(has(said, "Assets/Arena.unity: error: Fresh (\"Fresh\") has a PurrAnimator whose controller "
                         "(Assets/Fighter.controller) the editor hasn't exported. Build the game in the editor, then "
                         "build the player again (on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)"));
    unity_sources_free(&s);
}

// The names the game's code uses of a class's PurrAnimator are the controller's, and a parameter is of its kind; a
// clip's event names a struct of the game's that can be one
PURR_TEST(unity_animators_names_and_events_are_the_controllers)
{
    make_project(FACTS(NAME("parameter", "Punsh", "\"Trigger\"", "-1", "5") ", " NAME("parameter", "Speed", "\"Trigger\"", "-1", "6")
                       ", " NAME("state", "Wave", "null", "0", "7") ", " NAME("layer", "Upper", "null", "-1", "8") ", "
                       NAME("state", "Jab", "null", "-1", "9") ", " NAME("bone", "Hand", "null", "-1", "10") ", "
                       NAME("bone", "Root/Foot", "null", "-1", "11") ", " NAME("bone", "Root/Hand", "null", "-1", "12"),
                       HITBOX ", {\"function\": \"Step\", \"type\": \"Stepped\", \"refused\": \"`Step` has two float fields, "
                       "`a` and `b`, but a clip event carries one Float. Keep one and send the other in a second event.\"}"));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(!bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(has(said, "Assets/Brawler.cs:5: error: Brawler uses the parameter \"Punsh\", which isn't in the "
                         "controller. It has \"Speed\" and \"Punch\" (controller Assets/Fighter.controller, "
                         "PurrAnimator on Fighter (\"Fighter\") in Assets/Arena.unity). Use one of those, or add it "
                         "in Unity's Animator window\n"));
    PURR_CHECK(has(said, "Assets/Brawler.cs:6: error: Brawler uses the parameter \"Speed\" as a Trigger, but in the "
                         "controller it's a Float (controller Assets/Fighter.controller, PurrAnimator on Fighter "
                         "(\"Fighter\") in Assets/Arena.unity). Use SetFloat, or change it in Unity's "
                         "Animator window\n"));
    PURR_CHECK(has(said, "Assets/Brawler.cs:7: error: Brawler uses the state \"Wave\", which isn't in the controller "
                         "in layer 0 (\"Base Layer\"). That layer has \"Walk\" and \"Jab\" (controller "
                         "Assets/Fighter.controller, PurrAnimator on Fighter (\"Fighter\") in Assets/Arena.unity). "
                         "Use one of those (by name, or by path like \"Base Layer.Walk\"), or add the state in Unity's "
                         "Animator window"));
    PURR_CHECK(has(said, "Assets/Brawler.cs:8: error: Brawler uses the layer \"Upper\", which isn't in the "
                         "controller. It has \"Base Layer\" and \"Upper Body\""));
    PURR_CHECK(lacks(said, "Brawler.cs:9"));
    // An IK goal's bone by its path: one by its own name alone is offered its path
    PURR_CHECK(has(said, "Assets/Brawler.cs:10: error: Brawler uses the bone \"Hand\", which isn't in the "
                         "controller's avatar. Write a bone as its path under the PurrAnimator's object, with \"/\" "
                         "between names (controller Assets/Fighter.controller, PurrAnimator on Fighter (\"Fighter\") "
                         "in Assets/Arena.unity). Use \"Root/Hand\"\n"));
    PURR_CHECK(has(said, "Assets/Brawler.cs:11: error: Brawler uses the bone \"Root/Foot\", which isn't in the "
                         "controller's avatar. Write a bone as its path under the PurrAnimator's object, with \"/\" "
                         "between names (controller Assets/Fighter.controller, PurrAnimator on Fighter (\"Fighter\") "
                         "in Assets/Arena.unity). Use a path from the Hierarchy, like \"Root/Hand\""));
    PURR_CHECK(has(said, "Use a path from the Hierarchy, like \"Root/Hand\"\n"));
    PURR_CHECK(lacks(said, "Brawler.cs:12"));
    // Each once, however many objects have the class and the controller
    PURR_CHECK(times(said, "Brawler.cs:5:") == 1);
    PURR_CHECK(has(said, "Assets/Walk.anim: error: a clip has the event \"Step\". `Step` has two float fields, `a` and "
                         "`b`, but a clip event carries one Float. Keep one and send the other in a second event."));
    PURR_CHECK(lacks(said, "\"Wave\". ")); // (no struct of the game's: not the match's event)
    PURR_CHECK(lacks(said, "\"HitboxOn\""));
    unity_sources_free(&s);
}

// A clip's event whose Function names no struct of the game's, as a bought animation's has, is left out of the match
// and stops no build
PURR_TEST(unity_animators_leave_out_events_the_game_has_no_struct_for)
{
    make_project(FACTS(GOOD_NAMES, HITBOX));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(lacks(said, "error") && lacks(said, "has the event"));
    const char *declared = text_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(declared, "case 377071061: this.Send(Game.HitboxOn {"));
    PURR_CHECK(lacks(declared, "Stepped") && lacks(declared, "Waved"));
    unity_sources_free(&s);
}

// What a controller has that the match makes nothing of, as its export lists it: a warning of each kind at its file, once for
// the avatars it's played on
PURR_TEST(unity_animators_say_what_a_controller_has_that_does_nothing)
{
    make_project(FACTS(GOOD_NAMES, HITBOX));
#define IGNORED "in Assets/Fighter.controller\nadditiveReference Flinch\nikPass Upper Body\nwriteDefaults Jab\nbehaviour Combo on Jab\nwriteDefaults Big Walk\n" \
                "behaviour Steps on Big Walk\nbehaviour Steps on Base Layer\n"
    write_export(PAIR, ".txt", EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\n" IGNORED);
    write_export(AGED_PAIR, ".txt", EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\n" IGNORED);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(has(said, "Assets/Fighter.controller: warning: Fighter has Write Defaults off in the state Jab and 1 more, which does "
                         "nothing in the match. Turn it on\n"));
    PURR_CHECK(has(said, "Assets/Fighter.controller: warning: Fighter has IK Pass on in the layer Upper Body, which does nothing in the "
                         "match. Turn it off, and set IK goals in a [Simulate] method\n"));
    PURR_CHECK(has(said, "Assets/Fighter.controller: warning: Fighter has the behaviour Combo on Jab and 2 more, which never run. Check "
                         "the state in a [Simulate] method instead\n"));
    PURR_CHECK(has(said, "Assets/Fighter.controller: warning: Fighter has an Additive Reference Pose on the clip Flinch, which does "
                         "nothing in the match. Make that pose the clip's first frame\n"));
    PURR_CHECK(times(said, "Fighter.controller: warning: ") == 4);
    unity_sources_free(&s);
    // None of one that's in no PurrAnimator the match plays, or that has nothing of it
    write_export(PAIR, ".txt", EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\nin Assets/Fighter.controller\n");
    write_export(AGED_PAIR, ".txt", EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\n");
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(lacks(said, "Fighter.controller: warning: "));
    unity_sources_free(&s);
}

// The lines an export lists its clips' curves by, those that swap a sprite or a material said so: `least` at the start, held
// until `most` a tenth of a second in
#define A_CURVE(clip, type, property, least, most, path, swaps) \
    "curve\t" #clip "\tAssets/" #clip ".anim\t" type "\t" property "\t" least "\t" most "\t" path "\t" ROW_##clip "\t" swaps "\t0:" least ":1 0.1:" most ":1\n"
#define CURVE(clip, type, property, least, most, path) A_CURVE(clip, type, property, least, most, path, "0")
#define ROW_Jab JAB_CLIP
#define ROW_Walk WALK_CLIP
#define PLAYS(curves) EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\nin Assets/Fighter.controller\n" curves

// Fist, saved off under Fighter and Twin's hand, with a hitbox
#define A_FIST(id, above) A_FIST_OF(id, above, "0")
#define A_FIST_OF(id, above, active) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  - component: {fileID: " #id "04}\n  m_Name: Fist\n" \
    "  m_IsActive: " active "\n--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 1, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: " #above "01}\n" \
    "--- !u!65 &" #id "04\nBoxCollider:\n  m_GameObject: {fileID: " #id "00}\n  m_IsTrigger: 1\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n" \
    "  m_Center: {x: 0, y: 0, z: 0}\n"
#define HANDED(id, name, hand) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: " #hand "01}\n  m_Father: {fileID: 0}\n"

// What a clip of a PurrAnimator sets on the match's objects, as its export lists its curves: a warning at the clip, once for
// all that play it, where the object has what it sets, on or off
PURR_TEST(unity_animators_say_what_a_clip_sets_that_does_nothing)
{
    make_project(FACTS(GOOD_NAMES, HITBOX));
    static const char *const ring[] = {
        HANDED(10, "Fighter", 20) ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") SCRIPT(10, BRAWLER) A_FIST(20, 10),
        HANDED(11, "Twin", 21) ANIMATOR(11, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0") A_FIST(21, 11),
        NULL,
    };
    static const char *const heavy[] = {
        HANDED(10, "Fighter", 20) ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") SCRIPT(10, BRAWLER) A_FIST(20, 10)
        "--- !u!114 &2005\nMonoBehaviour:\n  m_GameObject: {fileID: 2000}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n"
        "  m_Mass: 1\n  m_LinearDamping: 0\n  m_IsKinematic: 1\n",
        NULL,
    };
    static const struct {
        const char *curves, *said[3];
    } cases[] = {
        // A class's own Enabled, the object of the PurrAnimator itself and a body's mass
        {PLAYS(CURVE(Jab, "Brawler", "m_Enabled", "0", "0", "")),
         {"Assets/Jab.anim: warning: Jab turns Fighter's Brawler off, which does nothing in the match. Do it with an event of the clip\n"}},
        {PLAYS(CURVE(Jab, "GameObject", "m_IsActive", "0", "1", "") CURVE(Jab, "BoxCollider", "m_Enabled", "0", "1", "Fist")
               CURVE(Walk, PURR_RIGIDBODY_GUID, "m_Mass", "1", "2", "Fist") CURVE(Walk, PURR_RIGIDBODY_GUID, "m_LinearDamping", "1", "2", "Fist")),
         {"Assets/Jab.anim: warning: Jab turns Fighter on and off, which does nothing in the match. Do it with an event of the clip\n",
          "Assets/Walk.anim: warning: Walk changes the Mass and Linear Damping of Fist's PurrRigidbody, which does nothing in the match. Do it with an event of the clip\n"}},
        // None of what the match plays, nor of what each machine shows itself
        {PLAYS(CURVE(Jab, "GameObject", "m_IsActive", "0", "1", "Fist")), {NULL}},
        {PLAYS(CURVE(Jab, "BoxCollider", "m_Enabled", "0", "1", "Fist") CURVE(Walk, "BoxCollider", "m_Size.x", "1", "2", "Fist")
               CURVE(Walk, "BoxCollider", "m_Size.y", "1", "2", "Fist") CURVE(Jab, "SpriteRenderer", "m_Color.a", "0", "1", "Fist")), {NULL}},
        // None of what is as the clip has it or may be, and of what isn't there
        {PLAYS(CURVE(Jab, "GameObject", "m_IsActive", "0", "0", "Fist") CURVE(Jab, "GameObject", "m_IsActive", "0", "1", "Foot")
               CURVE(Jab, "Game.Rig", "m_Weight", "1", "1", "Fist") CURVE(Jab, "SphereCollider", "m_Radius", "0", "1", "Fist")
               CURVE(Walk, "BoxCollider", "m_Size.x", "1", "1", "Fist")), {NULL}},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        write_export(PAIR, ".txt", cases[i].curves);
        write_scene("Arena.unity", "a41e0000000000000000000000000100", i == 1 ? heavy : ring);
        unity_sources s;
        static char said[32768];
        unity_assets_set_meshes(false);
        PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
        int count = 0;
        for (; cases[i].said[count]; count++) PURR_CHECK(has(said, cases[i].said[count]));
        PURR_CHECK(times(said, ".anim: warning: ") == count);
        unity_sources_free(&s);
    }
}

// Brawler's fields, which its PurrAnimator's clips set some of
#define FIELDED_FACTS(active) \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Brawler\", \"class\": \"Brawler\", " \
    "\"file\": \"Assets/Brawler.cs\", \"line\": 1, \"fields\": [" \
    "{\"name\": \"power\", \"key\": \"power\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, " \
    "{\"name\": \"reach\", \"key\": \"m_Reach\", \"kind\": \"state\", \"serialized\": true, \"shape\": 1}, " \
    "{\"name\": \"blocking\", \"key\": \"blocking\", \"kind\": \"state\", \"serialized\": true, \"shape\": 2}, " \
    "{\"name\": \"stance\", \"key\": \"stance\", \"kind\": \"state\", \"serialized\": true, \"shape\": 3}, " \
    "{\"name\": \"aim\", \"key\": \"aim\", \"kind\": \"state\", \"serialized\": true, \"shape\": 4}, " \
    "{\"name\": \"blow\", \"key\": \"blow\", \"kind\": \"state\", \"serialized\": true, \"shape\": 5}, " \
    "{\"name\": \"hidden\", \"key\": \"hidden\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}], " \
    "\"requires\": [], \"methods\": [], \"commands\": []}], \"shapes\": [{\"form\": \"number\", \"type\": \"int\"}, " \
    "{\"form\": \"number\", \"type\": \"float\"}, {\"form\": \"bool\", \"type\": \"bool\"}, " \
    "{\"form\": \"enum\", \"type\": \"Stance\", \"enum\": \"Stance\"}, {\"form\": \"float3\", \"type\": \"float3\", \"cs\": \"UnityEngine.Vector3\"}, " \
    "{\"form\": \"struct\", \"type\": \"Blow\", \"fields\": [{\"name\": \"weight\", \"key\": \"weight\", \"shape\": 1}]}], " \
    "\"enums\": [{\"name\": \"Stance\", \"members\": [\"Open\", \"Low\"], \"values\": [0, 1]}], " \
    "\"active\": " active ", \"animator\": [], \"clipEvents\": [" HITBOX "]}\n"
#define A_BRAWLER(id) \
    SCRIPT(id, BRAWLER) "  power: 3\n  m_Reach: 1.5\n  blocking: 1\n  stance: 1\n  aim: {x: 1, y: 2, z: 3}\n  blow:\n    weight: 4\n"

// What a clip sets of the match, which the match plays: on the entity, what each curve sets and what that is where none does
PURR_TEST(unity_animators_play_what_their_clips_set)
{
    static const char *const ring[] = {
        HANDED(10, "Fighter", 20) ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") A_BRAWLER(10) A_FIST_OF(20, 10, "0") A_BRAWLER(20), NULL,
    };
    static const char *const raised[] = {
        HANDED(10, "Fighter", 20) ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") A_BRAWLER(10) A_FIST_OF(20, 10, "1"), NULL,
    };
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    make_project(FIELDED_FACTS("false"));
    write_scene("Arena.unity", "a41e0000000000000000000000000100", ring);
    // A hitbox by its object, in a game whose code turns none: in the match, off, and turned by its shape, and its class
    write_export(PAIR, ".txt", PLAYS(CURVE(Jab, "GameObject", "m_IsActive", "0", "1", "Fist")));
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
    const char *text = text_of(&s, "Assets/Arena.unity"), *rows = text_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(text, "            Box3D.Box { sensor = true, off = true };\n") && has(text, "            UnityEngine.Inactive;\n"));
    PURR_CHECK(has(text, "Animator.SetByClips { animated = Fighter, sets = [Animator.SetByClip { curve = 0, thing = 0 }, Animator.SetByClip { curve = 0, thing = 1 }] };\n"));
    PURR_CHECK(has(rows, "world.Edit<Box3D.Sphere>(entity, shape) { shape.off = !on; }") && has(rows, "entity.Add(UnityEngine.Inactive);"));
    PURR_CHECK(has(rows, "    mixesLooks = true,\n    clipCurves = [Animator.ClipCurve { hash = 617012842, mixes = Animator.Mixes.Any }],\n    curveSets = 1,\n"));
    PURR_CHECK(has(rows, "    keys = [Animator.Key { holds = true }, Animator.Key { time = 0.100000001, value = 1, holds = true }],\n"));
    PURR_CHECK(lacks(rows, "Settle") && lacks(said, "warning"));
    unity_sources_free(&s);
    // ...and in one whose code turns objects off, as that does
    make_project(FIELDED_FACTS("true"));
    write_scene("Arena.unity", "a41e0000000000000000000000000100", ring);
    write_export(PAIR, ".txt", PLAYS(CURVE(Jab, "GameObject", "m_IsActive", "0", "1", "Fist")));
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
    text = text_of(&s, "Assets/Arena.unity"), rows = text_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(text, "            UnityEngine.InactiveSelf;\n") && lacks(text, "off = true"));
    PURR_CHECK(has(text, "Animator.SetByClips { animated = Fighter, sets = [Animator.SetByClip { curve = 0, thing = 0 }] };\n"));
    PURR_CHECK(has(rows, "entity.Send(UnityEngine.Settle { of = entity });\n") && lacks(rows, "shape.off"));
    PURR_CHECK(lacks(said, "warning"));
    unity_sources_free(&s);
    // A collider's Enabled, size and Is Trigger, and the class's fields
    make_project(FIELDED_FACTS("false"));
    write_scene("Arena.unity", "a41e0000000000000000000000000100", raised);
    write_export(PAIR, ".txt", PLAYS(CURVE(Jab, "BoxCollider", "m_Enabled", "0", "1", "Fist") CURVE(Jab, "BoxCollider", "m_Size.y", "1", "2", "Fist")
                                     CURVE(Jab, "BoxCollider", "m_IsTrigger", "0", "1", "Fist") CURVE(Walk, "Brawler", "power", "1", "2", "")
                                     CURVE(Walk, "Brawler", "m_Reach", "1", "2", "") A_CURVE(Walk, "Brawler", "stance", "0", "1", "", "1")
                                     CURVE(Jab, "Brawler", "blocking", "0", "1", "") CURVE(Jab, "Brawler", "aim.y", "0", "1", "")
                                     CURVE(Jab, "Brawler", "blow.weight", "0", "1", "") CURVE(Jab, "Brawler", "hidden", "0", "1", "")));
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
    text = text_of(&s, "Assets/Arena.unity"), rows = text_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(text, "        Animator.SetByClips { animated = this, sets = [Animator.SetByClip { curve = 3, thing = 3, rest = 3 }, "
                         "Animator.SetByClip { curve = 4, thing = 4, rest = 1.5 }, Animator.SetByClip { curve = 5, thing = 5, rest = 1 }, "
                         "Animator.SetByClip { curve = 6, thing = 6, rest = 1 }, Animator.SetByClip { curve = 7, thing = 7, rest = 2 }, "
                         "Animator.SetByClip { curve = 8, thing = 8, rest = 4 }] };\n"));
    PURR_CHECK(has(text, "            Animator.SetByClips { animated = Fighter, sets = [Animator.SetByClip { curve = 0, thing = 0, rest = 1 }, "
                         "Animator.SetByClip { curve = 1, thing = 1, rest = 1 }, Animator.SetByClip { curve = 2, thing = 2, rest = 1 }] };\n"));
    PURR_CHECK(has(text, "            UnityBoxColliderShape;\n") && has(rows, "component UnityBoxColliderShape\n"));
    static const char *const sets[] = {
        "set.size.y = value;", "shape.sensor = on;", "set.power = int(value);", "set.reach = value;", "set.stance = Stance(int(value));", "set.blocking = on;",
        "set.aim.y = value;", "set.blow.weight = value;",
    };
    for (size_t i = 0; i < sizeof sets / sizeof sets[0]; i++) PURR_CHECK(has(rows, sets[i]));
    // (each blends by what it is)
    PURR_CHECK(times(rows, "mixes = Animator.Mixes.Any }") == 3 && times(rows, "mixes = Animator.Mixes.Whole }") == 1 && times(rows, "mixes = Animator.Mixes.Most }") == 1);
    // What the object isn't saved with has nothing to go back to
    PURR_CHECK(has(said, "Assets/Jab.anim: warning: Jab changes the Hidden of Fighter's Brawler, which does nothing in the match. Do it with an event of the "
                         "clip\n") && times(said, "warning") == 1);
    unity_sources_free(&s);
}

// A hitbox that a clip has on for less than a tick, by the speed its state plays at and the scenes' tick rate
PURR_TEST(unity_animators_say_what_is_on_for_less_than_a_tick)
{
#define SHORT(keys) EXPORTED "clips " JAB_CLIP " " WALK_CLIP "\nin Assets/Fighter.controller\n" \
    "curve\tJab\tAssets/Jab.anim\tGameObject\tm_IsActive\t0\t1\tFist\t" JAB_CLIP "\t0\t" keys "\n"
#define MANAGER(rate) "--- !u!114 &9001\nMonoBehaviour:\n  m_Enabled: 1\n  _tickRate: " rate "\n"
#define RUNNER(rate, over) "--- !u!114 &9002\nMonoBehaviour:\n  m_Enabled: 1\n  ownTickRate: " rate "\n  overrideTickRate: " over "\n"
#define TOO_SHORT(on, tick) "Assets/Jab.anim: warning: Jab has Fist on for " on " s, less than a tick (" tick " s), so it can hit nothing. " \
    "Make it longer, or raise the tick rate\n"
    static const struct {
        const char *keys, *rates, *speed, *said;
    } cases[] = {
        {SHORT("0:0:1 0.1:1:1 0.12:0:1"), MANAGER("30") RUNNER("60", "0"), "1", TOO_SHORT("0.02", "0.033")},
        {SHORT("0:0:1 0.1:1:1 0.12:0:1"), MANAGER("30") RUNNER("60", "1"), "1", NULL}, // (a tick is 0.017 s)
        {SHORT("0:0:1 0.1:1:1 0.12:0:1"), MANAGER("60"), "2", TOO_SHORT("0.01", "0.017")}, // Its state plays it twice as fast
        {SHORT("0:0:1 0.1:1:1 0.2:0:1"), MANAGER("30"), "1", NULL},
        {SHORT("0:0:1 0.1:1:1"), MANAGER("30"), "1", NULL}, // On until the state is left
        {SHORT("0:1:1 0.02:0:1"), MANAGER("30"), "1", TOO_SHORT("0.02", "0.033")},
        {SHORT("0:0:1 0.1:1:1 0.12:0:1"), "", "1", NULL}, // No scene says how long a tick is
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        make_project(FACTS(GOOD_NAMES, HITBOX));
        const char *const ring[] = {
            HANDED(10, "Fighter", 20) ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") SCRIPT(10, BRAWLER) A_FIST(20, 10), cases[i].rates, NULL,
        };
        write_scene("Arena.unity", "a41e0000000000000000000000000100", ring);
        char export[4096], *jab;
        snprintf(export, sizeof export, controller_export, PAIR, "Punch");
        jab = strstr(export, "\"path\": \"Base Layer.Jab\"");
        PURR_CHECK(jab != NULL);
        if (!jab) return;
        char speed[32];
        const size_t n = (size_t)snprintf(speed, sizeof speed, "\"speed\": %s, ", cases[i].speed);
        memmove(jab + n, jab, strlen(jab) + 1);
        memcpy(jab, speed, n);
        write_export(PAIR, ".json", export);
        write_export(PAIR, ".txt", cases[i].keys);
        unity_sources s;
        static char said[32768];
        unity_assets_set_meshes(false);
        PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
        PURR_CHECK(cases[i].said ? has(said, cases[i].said) : lacks(said, "less than a tick"));
        unity_sources_free(&s);
    }
}

static const char *source_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

// What the clips change of the looks, which each machine plays itself: the map lists it, without what's the match's, and the
// controller tells what plays. Where a state leaves what it doesn't set, its rows say which clip has what
PURR_TEST(unity_animators_list_the_looks_their_clips_change)
{
    make_project(FACTS(GOOD_NAMES, HITBOX));
    static const char *const ring[] = {
        HANDED(10, "Fighter", 20) ANIMATOR(10, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") SCRIPT(10, BRAWLER) A_FIST(20, 10), NULL,
    };
    write_scene("Arena.unity", "a41e0000000000000000000000000100", ring);
    write_export(PAIR, ".txt", PLAYS(A_CURVE(Jab, "SpriteRenderer", "m_Sprite", "0", "1", "Fist", "1") CURVE(Jab, "GameObject", "m_IsActive", "0", "1", "Fist")
                                     CURVE(Jab, "SpriteRenderer", "m_Color.a", "1", "1", "Fist") CURVE(Jab, "Light", "m_Intensity", "0", "1", "Gone")
                                     CURVE(Walk, "SpriteRenderer", "m_Color.a", "0", "1", "Fist") CURVE(Walk, "SpriteRenderer", "m_Color.r", "0", "1", "Fist")));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
#define FIST(property, set) "{\"path\": \"Fist\", \"type\": \"SpriteRenderer\", \"property\": \"" property "\", \"set\": " set "}"
#define OF_PAIR "\"controller\": \"" CONTROLLER "\", \"controllerFile\": 9100000, \"avatar\": \"" AVATAR "\", \"avatarFile\": 9000000, "
    PURR_CHECK(has(s.map, OF_PAIR "\"mixed\": false, \"curves\": [" FIST("m_Sprite", "0") ", " FIST("m_Color.a", "0") ", " FIST("m_Color.r", "0") "]}"));
    const char *rows = source_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(rows, "    tellsClips = true,\n    hash = ") && lacks(rows, "leaves = true"));
    PURR_CHECK(has(rows, "    looks = [Animator.LookSet { clip = Animator.Clip.C_" JAB_CLIP " }],\n    lookSets = 0,\n"));
    unity_sources_free(&s);
    // Jab leaves the red that Walk sets, which has no sprite to set
    char export[4096];
    snprintf(export, sizeof export, controller_export, PAIR, "Punch");
    char *jab = strstr(export, "\"path\": \"Base Layer.Jab\"");
    PURR_CHECK(jab != NULL);
    if (!jab) return;
    static const char leaves[] = "\"leaves\": true, ";
    memmove(jab + sizeof leaves - 1, jab, strlen(jab) + 1);
    memcpy(jab, leaves, sizeof leaves - 1);
    write_export(PAIR, ".json", export);
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
    PURR_CHECK(has(s.map, OF_PAIR "\"mixed\": true, \"curves\": [" FIST("m_Sprite", "0") ", " FIST("m_Color.a", "1") ", " FIST("m_Color.r", "2") "]}"));
    rows = source_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(rows, "    looks = [Animator.LookSet { clip = Animator.Clip.C_" JAB_CLIP ", swaps = true }, "
                         "Animator.LookSet { clip = Animator.Clip.C_" WALK_CLIP ", set = 1 }, Animator.LookSet { clip = Animator.Clip.C_" JAB_CLIP ", set = 1 }, "
                         "Animator.LookSet { clip = Animator.Clip.C_" WALK_CLIP ", set = 2 }, Animator.LookSet { clip = Animator.Clip.C_" JAB_CLIP ", set = 3 }],\n"
                         "    lookSets = 3,\n    mixesLooks = true,\n    clipCurves = [Animator.ClipCurve { hash = 617012842, set = 3, mixes = Animator.Mixes.Any }],\n"));
    PURR_CHECK(times(rows, "leaves = true") == 1 && lacks(rows, "curvesKeep") && has(rows, "Animator.CurveOf(a, one.curve, one.rest);"));
    unity_sources_free(&s);
    // ...and a hitbox that Walk turns on, which is then kept as it was at the last tick
    write_export(PAIR, ".txt", PLAYS(CURVE(Walk, "GameObject", "m_IsActive", "0", "1", "Fist")));
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
    rows = source_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(rows, "    curveSets = 1,\n    curvesKeep = true,\n") && has(rows, "system SetWhatClipsSet(mut Animator.SetByClips by, "));
    PURR_CHECK(has(rows, "Animator.CurveOf(a, one.curve, one.rest, by.sets[i].moved);"));
    unity_sources_free(&s);
    // None of it for one whose clips change none
    write_export(PAIR, ".txt", PLAYS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said, 1));
    PURR_CHECK(lacks(s.map, "\"looks\"") && lacks(source_of(&s, UNITY_ANIMATORS_PATH), "tellsClips"));
    unity_sources_free(&s);
}

// Two parameters whose names have one hash, which code finds them by, are an error at the controller, and two clip events'
// at the clip; an export purr can't read leaves its PurrAnimator out, with what's wrong with it
PURR_TEST(unity_animators_names_of_one_hash_and_a_bad_export)
{
    make_project(FACTS(NAME("parameter", "plumless", "\"Float\"", "-1", "5"),
                       "{\"function\": \"plumless\", \"type\": \"One\"}, {\"function\": \"buckeroo\", \"type\": \"Two\"}"));
    static const char *const names[] = {"plumless", "buckeroo"};
    char export[4096], clip[1024];
    snprintf(export, sizeof export, controller_export, PAIR, names[1]);
    char *speed = strstr(export, "Speed");
    PURR_CHECK(speed != NULL);
    if (!speed) return;
    memmove(speed + 8, speed + 5, strlen(speed + 5) + 1);
    memcpy(speed, names[0], 8);
    write_export(PAIR, ".json", export);
    snprintf(clip, sizeof clip, "{ \"name\": \"C_" JAB_CLIP "\", \"called\": \"Jab\", \"file\": \"animators/" JAB_CLIP ".clip\", "
             "\"length\": 0.5, \"frames\": 3, \"events\": [{ \"function\": \"%s\" }, { \"function\": \"%s\" }] }\n", names[0], names[1]);
    write_export(JAB_CLIP, ".json", clip);
    write_export(AGED_PAIR, ".json", "{ \"name\": \"K_" AGED_PAIR "\", \"machine\": [] }\n");
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(!bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(has(said, "Assets/Fighter.controller: error: the parameters \"plumless\" and \"buckeroo\" of Assets/Fighter.controller "
                         "have the same hash, which the code finds them by. Rename one of them\n"));
    PURR_CHECK(has(said, "Assets/Jab.anim: error: the clip events \"plumless\" and \"buckeroo\" have the same hash"));
    PURR_CHECK(has(said, "Aged (\"Aged\") has a PurrAnimator whose controller (Assets/Aged.controller) purr can't read as the "
                         "editor exported it"));
    unity_sources_free(&s);
}

// The Animator package is in a Unity project's build where a prefab or a scene has a PurrAnimator, with no line for it
PURR_TEST(unity_animators_bring_their_package)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    const char *names[3];
    const int count = unity_physics_packages(SCRATCH "/Assets", names);
    PURR_CHECK(count == 1 && strcmp(names[0], "animator") == 0);
}

// A GameObject `id` (its documents id00, id01...) at `at`, under `father` (0 for none), its children `children`, its
// components' lines `more`
#define NODE(id, name, at, father, children, more) SCALED(id, name, at, "{x: 1, y: 1, z: 1}", father, children, more)
#define SCALED(id, name, at, scale, father, children, more) PLACED(id, name, at, "{x: 0, y: 0, z: 0, w: 1}", scale, father, children, more)
#define TURNED(id, name, at, turn, father, children, more) PLACED(id, name, at, turn, "{x: 1, y: 1, z: 1}", father, children, more)
#define PLACED(id, name, at, turn, scale, father, children, more) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" more "  m_Name: " name "\n" \
    "  m_IsActive: 1\n--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n" \
    "  m_LocalRotation: " turn "\n  m_LocalPosition: " at "\n  m_LocalScale: " scale "\n" \
    "  m_Children:" children "\n  m_Father: {fileID: " #father "}\n"
#define HAS(id, k) "  - component: {fileID: " #id "0" #k "}\n"
#define ZERO "{x: 0, y: 0, z: 0}"

static const char *const ring[] = {
    // Boxer: an animator on a kinematic body, a box and a trigger on its hand
    NODE(20, "Boxer", "{x: 2, y: 0, z: 0}", 0, "\n  - {fileID: 2101}", HAS(20, 2) HAS(20, 3))
    ANIMATOR(20, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0")
    "--- !u!114 &2003\nMonoBehaviour:\n  m_GameObject: {fileID: 2000}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 1\n",
    NODE(21, "Root", ZERO, 2001, "\n  - {fileID: 2201}", ""),
    NODE(22, "Hand", "{x: 0, y: 1, z: 0}", 2101, " []", HAS(22, 2) HAS(22, 3))
    "--- !u!65 &2202\nBoxCollider:\n  m_GameObject: {fileID: 2200}\n  m_Enabled: 1\n  m_IsTrigger: 1\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0.5}\n"
    "--- !u!135 &2203\nSphereCollider:\n  m_GameObject: {fileID: 2200}\n  m_Enabled: 1\n  m_IsTrigger: 1\n"
    "  m_Radius: 0.25\n  m_Center: {x: 0, y: 0.5, z: 0}\n",
    // Statue: an animator with no body, a box on its root bone
    NODE(23, "Statue", "{x: 0, y: 0, z: 5}", 0, "\n  - {fileID: 2401}", HAS(23, 2)) ANIMATOR(23, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NODE(24, "Root", ZERO, 2301, " []", HAS(24, 2))
    "--- !u!65 &2402\nBoxCollider:\n  m_GameObject: {fileID: 2400}\n  m_Enabled: 1\n  m_IsTrigger: 0\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n",
    // Giant: its root bone twice the size in the scene, a capsule along x on its hand
    NODE(25, "Giant", "{x: 0, y: 0, z: 9}", 0, "\n  - {fileID: 2601}", HAS(25, 2) HAS(25, 3))
    ANIMATOR(25, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0")
    "--- !u!114 &2503\nMonoBehaviour:\n  m_GameObject: {fileID: 2500}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 1\n",
    SCALED(26, "Root", ZERO, "{x: 2, y: 2, z: 2}", 2501, "\n  - {fileID: 2701}", ""),
    NODE(27, "Hand", "{x: 0, y: 1, z: 0}", 2601, " []", HAS(27, 2))
    "--- !u!136 &2702\nCapsuleCollider:\n  m_GameObject: {fileID: 2700}\n  m_Enabled: 1\n  m_IsTrigger: 1\n"
    "  m_Radius: 0.1\n  m_Height: 1\n  m_Direction: 0\n  m_Center: {x: 0, y: 0, z: 0}\n",
    NULL,
};

static const char *const corner[] = {
    // Doll: a kinematic body of its own on its root bone, and a box on that and on the hand under it. Rag: a dynamic one
    NODE(60, "Doll", ZERO, 0, "\n  - {fileID: 6101}", HAS(60, 2)) ANIMATOR(60, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NODE(61, "Root", ZERO, 6001, "\n  - {fileID: 6201}", HAS(61, 2) HAS(61, 3))
    "--- !u!114 &6103\nMonoBehaviour:\n  m_GameObject: {fileID: 6100}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 1\n"
    "--- !u!65 &6102\nBoxCollider:\n  m_GameObject: {fileID: 6100}\n  m_Enabled: 1\n  m_IsTrigger: 0\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n",
    NODE(62, "Hand", "{x: 0, y: 1, z: 0}", 6101, " []", HAS(62, 2))
    "--- !u!65 &6202\nBoxCollider:\n  m_GameObject: {fileID: 6200}\n  m_Enabled: 1\n  m_IsTrigger: 0\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n",
    NODE(63, "Rag", "{x: 5, y: 0, z: 0}", 0, "\n  - {fileID: 6401}", HAS(63, 2)) ANIMATOR(63, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NODE(64, "Root", ZERO, 6301, " []", HAS(64, 2) HAS(64, 3))
    "--- !u!114 &6403\nMonoBehaviour:\n  m_GameObject: {fileID: 6400}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 0\n"
    "--- !u!65 &6402\nBoxCollider:\n  m_GameObject: {fileID: 6400}\n  m_Enabled: 1\n  m_IsTrigger: 0\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n",
    NULL,
};

// A kinematic body of its own on a bone goes with it, and a collider on a bone under that where the bone is on the body; a
// dynamic one is where the physics has it, said
PURR_TEST(unity_animators_bodies_on_bones)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene("Corner.unity", "a41e0000000000000000000000000107", corner);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, 2));
    const char *text = text_of(&s, "Assets/Corner.unity");
    PURR_CHECK(has(text, "Animator.Posed { animated = Doll, above = Doll, bone = 0 };\n"));
    PURR_CHECK(has(text, "Animator.Posed { animated = Doll, above = Doll.Root, bone = 1, under = 0 };\n"));
    PURR_CHECK(times(text, "Box3D.AtBone;\n") == 2 && times(text, "Box3D.BoxAt {") == 3 && times(text, "OnBone {") == 0);
    PURR_CHECK(times(said, "warning:") == 1);
    PURR_CHECK(has(said, "Root (\"Rag/Root\") has a BoxCollider on the bone \"Root\" of the PurrAnimator on Rag (\"Rag\"), which "
                         "doesn't follow the bone because its PurrRigidbody (on Root) isn't kinematic, so physics moves it. Turn on "
                         "its Is Kinematic, or move the PurrRigidbody to the animator's object or one above it"));
    unity_sources_free(&s);
}

// A collider on a bone follows the bone's pose on its body each tick, from where the scene has it in the bone's frame;
// one that can't is said
PURR_TEST(unity_animators_colliders_follow_bones)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene("Ring.unity", "a41e0000000000000000000000000101", ring);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, true));
    const char *text = text_of(&s, "Assets/Ring.unity");
    // The hand's first collider, the box, on the body half a metre ahead of the bone; its sphere stays, said
    PURR_CHECK(has(text, "        Box3D.Box { offset = float3(0, 1, 0.5), sensor = true };\n"));
    PURR_CHECK(has(text, "        Animator.OnBone { animated = Boxer, bone = 1, center = float3(0, 0, 0.5), "
                         "size = float3(1, 1, 1) };\n"));
    // The giant's capsule, twice its size by its root bone's scale, which is what a pose's scale grows it from
    PURR_CHECK(has(text, "        Box3D.Capsule { radius = 0.2, offset = float3(0, 2, 0), rotation = quaternion(0, 0, "));
    PURR_CHECK(has(text, "        Animator.OnBone { animated = Giant, bone = 1, shape = Animator.BoneShape.Capsule, axis = quaternion(0, 0, "));
    PURR_CHECK(has(text, "size = float3(0.2, 2, 0), rest = float3(2, 2, 2) };\n"));
    PURR_CHECK(times(text, "OnBone {") == 2 && times(text, "OnBoneAt") == 0);
    PURR_CHECK(has(said, "Hand (\"Boxer/Root/Hand\") has a BoxCollider on the bone \"Root/Hand\" of the PurrAnimator "
                         "on Boxer (\"Boxer\"), which follows the bone, but the object's SphereCollider doesn't. Only "
                         "the first collider on an object follows a bone. Move the others to child objects of the bone"));
    // The statue's, with no body, is a static one that goes with its bone's Transform, as large as that has it
    PURR_CHECK(lacks(said, "Statue"));
    PURR_CHECK(has(text, "Animator.Posed { animated = Statue, above = Statue, bone = 0 };\n"));
    PURR_CHECK(has(text, "        Box3D.BoxAt { size = float3(1, 1, 1) };\n"));
    unity_sources_free(&s);

    // Where code sizes objects it finds, each also has what the animator's object and the bone were as it was made
    // (Box3D.OnBoneAt), from which it grows with that object
    static const char facts[] = FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE);
    static char sizes[sizeof facts + 100];
    snprintf(sizes, sizeof sizes, "{\"movesTransforms\": true, \"scalesSet\": true, \"scalesFound\": true, %s", facts + 1);
    make_project(sizes);
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene("Ring.unity", "a41e0000000000000000000000000101", ring);
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, true));
    text = text_of(&s, "Assets/Ring.unity");
    PURR_CHECK(has(text, "        Box3D.OnBoneAt;\n") && has(text, "        Box3D.OnBoneAt { rest = float3(2, 2, 2) };\n"));
    PURR_CHECK(times(text, "OnBone {") == 2 && times(text, "OnBoneAt") == 2);
    unity_sources_free(&s);
}

// A PurrRigidbody2D's MonoBehaviour on GameObject `id`, of Body Type `type` (0 Dynamic, 1 Kinematic, 2 Static), and a
// BoxCollider2D
#define BODY2D(id, type) \
    "--- !u!114 &" #id "03\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_2D_GUID ", type: 3}\n  m_BodyType: " #type "\n"
#define BOX2D(id) \
    "--- !u!61 &" #id "04\nBoxCollider2D:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n  m_IsTrigger: 0\n" \
    "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 2}\n"

static const char *const yard[] = {
    // Root motion on a dynamic 2D body, a kinematic one, scenery (a 2D collider and no body) and an object with none
    NODE(30, "Runner", ZERO, 0, " []", HAS(30, 2) HAS(30, 3) HAS(30, 4)) ANIMATOR(30, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1")
    BODY2D(30, 0) BOX2D(30),
    NODE(31, "Glider", "{x: 3, y: 0, z: 0}", 0, " []", HAS(31, 2) HAS(31, 3) HAS(31, 4))
    ANIMATOR(31, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") BODY2D(31, 1) BOX2D(31),
    NODE(32, "Pillar", "{x: 6, y: 0, z: 0}", 0, " []", HAS(32, 2) HAS(32, 4))
    ANIMATOR(32, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1") BOX2D(32),
    NODE(33, "Banner", "{x: 9, y: 0, z: 0}", 0, " []", HAS(33, 2)) ANIMATOR(33, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1"),
    NULL,
};

static const char *const mirror[] = {
    // An animator under an object that's flipped, and one beside it that isn't
    SCALED(35, "Mirror", ZERO, "{x: -1, y: 1, z: 1}", 0, "\n  - {fileID: 3601}", ""),
    NODE(36, "Double", ZERO, 3501, " []", HAS(36, 2)) ANIMATOR(36, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1"),
    NODE(37, "Actor", ZERO, 0, " []", HAS(37, 2)) ANIMATOR(37, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1"),
    NULL,
};

// Root motion under what is scaled goes as Unity's does by a component of the package's (packages/animator/test/
// root_apart.purr), which only an animator has that something scaled is above, or may be
PURR_TEST(unity_animators_root_motion_under_a_scale)
{
    static const char facts[] = FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE);
    static char parents[sizeof facts + 100], said[32768];
    snprintf(parents, sizeof parents, "{\"setsParents\": true, %s", facts + 1);
    for (int given = 0; given < 2; given++) { // ...and, given parents by code, each
        make_project(given ? parents : facts);
        sys_remove_tree(SCRATCH "/Assets/Arena.unity");
        sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
        write_scene("Mirror.unity", "a41e0000000000000000000000000108", mirror);
        unity_sources s;
        unity_assets_set_meshes(false);
        PURR_CHECK(bake_saying(&s, said, sizeof said, 0));
        const char *text = text_of(&s, "Assets/Mirror.unity");
        PURR_CHECK(times(text, "Animator.Animated { controller = Animator.Controller.K_" PAIR ", applyRootMotion = true };\n") == 2);
        // The flipped one is an entity for it (unity_plain.inc): folded, it wouldn't tell which way the object turns
        PURR_CHECK(has(text, "    entity Mirror // Mirror\n") && times(text, "applyRootMotion = true };\n            Animator.RootMovesApart;\n") == 1);
        PURR_CHECK(times(text, "applyRootMotion = true };\n        Animator.RootMovesApart;\n") == (given ? 1 : 0));
        unity_sources_free(&s);
    }
}

// Each type of 2D body has its animator beside it, which root motion moves it by (packages/animator/test/bodies.purr)
PURR_TEST(unity_animators_root_motion_on_2d_bodies)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene("Yard.unity", "a41e0000000000000000000000000102", yard);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, 2));
    PURR_CHECK(lacks(said, "error"));
    const char *text = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(times(text, "Animator.Animated { controller = Animator.Controller.K_" PAIR ", applyRootMotion = true };") == 4);
    PURR_CHECK(lacks(text, "RootMovesApart")); // (nothing above any is scaled, and its game is as before)
    PURR_CHECK(times(text, "Box2D.Body {") == 3 && has(text, "Box2D.Body { type = Box2D.BodyType.Kinematic")
               && has(text, "Box2D.Body { type = Box2D.BodyType.Static"));
    unity_sources_free(&s);
}

static const char *const stage[] = {
    // Bodies root motion moves, each under a GameObject with no script: two sized by it, and one only moved
    SCALED(40, "Large", ZERO, "{x: 2, y: 2, z: 2}", 0, "\n  - {fileID: 4101}\n  - {fileID: 4201}", ""),
    NODE(41, "Flat", ZERO, 4001, " []", HAS(41, 2) HAS(41, 3) HAS(41, 4)) ANIMATOR(41, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1")
    BODY2D(41, 0) BOX2D(41),
    NODE(42, "Round", ZERO, 4001, " []", HAS(42, 2) HAS(42, 3)) ANIMATOR(42, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1")
    "--- !u!114 &4203\nMonoBehaviour:\n  m_GameObject: {fileID: 4200}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n",
    NODE(43, "Away", "{x: 9, y: 0, z: 0}", 0, "\n  - {fileID: 4401}", ""),
    NODE(44, "Beside", ZERO, 4301, " []", HAS(44, 2) HAS(44, 3) HAS(44, 4)) ANIMATOR(44, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1")
    BODY2D(44, 0) BOX2D(44),
    NULL,
};

static void bake_with(const char *facts, const char *scene, const char *const *nodes, char *said, const size_t size, unity_sources *s)
{
    make_project(facts);
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene(scene, "a41e0000000000000000000000000108", nodes);
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(s, said, size, 2));
    PURR_CHECK(lacks(said, "error"));
}

// ...and so under a GameObject with no script that is an entity because code asks for a place under it (unity_plain.inc)
PURR_TEST(unity_animators_bodies_sized_from_above)
{
    static const char facts[] = FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE);
    static char asked[sizeof facts + 100], said[32768];
    unity_sources s;
    bake_with(facts, "Stage.unity", stage, said, sizeof said, &s);
    PURR_CHECK(times(text_of(&s, "Assets/Stage.unity"), "RootMovesApart;\n") == 2 && lacks(text_of(&s, "Assets/Stage.unity"), "entity Large"));
    unity_sources_free(&s);
    // Where code asks a place under the parent
    snprintf(asked, sizeof asked, "{\"localPlaceOfAny\": true, %s", facts + 1);
    bake_with(asked, "Stage.unity", stage, said, sizeof said, &s);
    const char *text = text_of(&s, "Assets/Stage.unity");
    PURR_CHECK(has(text, "    entity Large // Large\n") && has(text, "    entity Away // Away\n"));
    PURR_CHECK(times(text, "Animator.RootMovesApart;\n") == 2);
    unity_sources_free(&s);
    // ...and what only moves one may size it once code sets a scale
    snprintf(asked, sizeof asked, "{\"localPlaceOfAny\": true, \"scalesSet\": true, %s", facts + 1);
    bake_with(asked, "Stage.unity", stage, said, sizeof said, &s);
    PURR_CHECK(times(text_of(&s, "Assets/Stage.unity"), "RootMovesApart") == 3);
    unity_sources_free(&s);
}

static const char *const wings[] = {
    // Animated objects with no body: one under what is evenly sized, one straight under what isn't, which may turn as it plays,
    // and one turned under it
    SCALED(40, "Large", ZERO, "{x: 2, y: 2, z: 2}", 0, "\n  - {fileID: 4101}", ""),
    NODE(41, "Flat", ZERO, 4001, " []", HAS(41, 2)) ANIMATOR(41, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1"),
    SCALED(42, "Wide", ZERO, "{x: 3, y: 1, z: 0.5}", 0, "\n  - {fileID: 4301}", ""),
    NODE(43, "Straight", ZERO, 4201, " []", HAS(43, 2)) ANIMATOR(43, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1"),
    SCALED(44, "Broad", ZERO, "{x: 3, y: 1, z: 0.5}", 0, "\n  - {fileID: 4501}", ""),
    TURNED(45, "Aside", ZERO, "{x: 0, y: 0.70710678, z: 0, w: 0.70710678}", 4401, " []", HAS(45, 2)) ANIMATOR(45, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "1"),
    NULL,
};

// ...and one that's an entity because it's uneven and root motion moves something under it
PURR_TEST(unity_animators_turned_under_an_uneven_scale)
{
    static const char facts[] = FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE);
    static char asked[sizeof facts + 100], said[32768];
    unity_sources s;
    bake_with(facts, "Wings.unity", wings, said, sizeof said, &s);
    const char *text = text_of(&s, "Assets/Wings.unity");
    PURR_CHECK(lacks(text, "entity Large") && has(text, "    entity Wide // Wide\n") && has(text, "    entity Broad // Broad\n"));
    PURR_CHECK(times(text, "Animator.RootMovesApart;\n") == 3);
    unity_sources_free(&s);
    snprintf(asked, sizeof asked, "{\"localPlaceOfAny\": true, %s", facts + 1);
    bake_with(asked, "Wings.unity", wings, said, sizeof said, &s);
    text = text_of(&s, "Assets/Wings.unity");
    PURR_CHECK(has(text, "    entity Large // Large\n") && has(text, "    entity Wide // Wide\n"));
    PURR_CHECK(times(text, "Animator.RootMovesApart;\n") == 3);
    unity_sources_free(&s);
}

#define COLLIDER2D(id, k, type, class, more) \
    "--- !u!" #type " &" #id "0" #k "\n" class ":\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n  m_IsTrigger: 1\n" more

static const char *const dojo[] = {
    // Kicker: an animator on a kinematic 2D body, three colliders on its hand, one of an object on the hand
    NODE(50, "Kicker", "{x: 2, y: 0, z: 0}", 0, "\n  - {fileID: 5101}", HAS(50, 2) HAS(50, 3))
    ANIMATOR(50, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0") BODY2D(50, 1),
    NODE(51, "Root", ZERO, 5001, "\n  - {fileID: 5201}", ""),
    NODE(52, "Hand", "{x: 0, y: 1, z: 0}", 5101, "\n  - {fileID: 5301}", HAS(52, 4) HAS(52, 5) HAS(52, 6) HAS(52, 7))
    BOX2D(52)
    COLLIDER2D(52, 5, 58, "CircleCollider2D", "  m_Offset: {x: 0.5, y: 0}\n  m_Radius: 0.25\n")
    COLLIDER2D(52, 6, 70, "CapsuleCollider2D", "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 0.5, y: 2}\n  m_Direction: 0\n")
    COLLIDER2D(52, 7, 68, "EdgeCollider2D", "  m_Offset: {x: 0, y: 0}\n  m_EdgeRadius: 0\n  m_Points:\n  - {x: -1, y: 0}\n  - {x: 1, y: 0}\n"),
    NODE(53, "Blade", "{x: 1, y: 0, z: 0}", 5201, " []", HAS(53, 4)) BOX2D(53),
    // Statue: no body at all, a circle on its root
    NODE(54, "Statue", "{x: 5, y: 0, z: 0}", 0, "\n  - {fileID: 5501}", HAS(54, 2)) ANIMATOR(54, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NODE(55, "Root", ZERO, 5401, " []", HAS(55, 5)) COLLIDER2D(55, 5, 58, "CircleCollider2D", "  m_Offset: {x: 0, y: 0}\n  m_Radius: 0.5\n"),
    // Doll: a body of its own on its root
    NODE(56, "Doll", "{x: 9, y: 0, z: 0}", 0, "\n  - {fileID: 5701}", HAS(56, 2)) ANIMATOR(56, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NODE(57, "Root", ZERO, 5601, " []", HAS(57, 3) HAS(57, 4)) BODY2D(57, 1) BOX2D(57),
    // Rag: the same, dynamic
    NODE(58, "Rag", "{x: 13, y: 0, z: 0}", 0, "\n  - {fileID: 5901}", HAS(58, 2)) ANIMATOR(58, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
    NODE(59, "Root", ZERO, 5801, " []", HAS(59, 3) HAS(59, 4)) BODY2D(59, 0) BOX2D(59),
    NULL,
};

// Every 2D collider on a bone, however many its object has, goes on the body where the bone's Transform has it, from its
// points on its own object (Box2D.PolygonAt and the like), as one that code moves; and one with no body as scenery does
PURR_TEST(unity_animators_2d_colliders_follow_bones)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene("Dojo.unity", "a41e0000000000000000000000000106", dojo);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, 2));
    const char *text = text_of(&s, "Assets/Dojo.unity");
    PURR_CHECK(has(text, "            Animator.Posed { animated = Kicker, above = Kicker, bone = 1 };\n"));
    PURR_CHECK(has(text, "            Box2D.PolygonAt { points = [float2(0.5, -1), float2(0.5, 1), float2(-0.5, 1), float2(-0.5, -1)] };\n"));
    PURR_CHECK(has(text, "            Box2D.CircleAt { center = float2(0.5, 0), radius = 0.25 };\n"));
    PURR_CHECK(has(text, "            Box2D.CapsuleAt { a = float2(0, -1), b = float2(0, 1), radius = 0.25 };\n"));
    PURR_CHECK(has(text, "            Box2D.SegmentAt { a = float2(-1, 0), b = float2(1, 0) };\n"));
    // The blade's, on an object the hand holds
    PURR_CHECK(has(text, "                Box2D.PolygonAt {"));
    PURR_CHECK(has(text, "            Animator.Posed { animated = Statue, above = Statue, bone = 0 };\n"));
    PURR_CHECK(has(text, "            Box2D.CircleAt { radius = 0.5 };\n"));
    // A kinematic body of its own goes with the bone, and its colliders are as large as the bone is
    PURR_CHECK(has(text, "            Animator.Posed { animated = Doll, above = Doll, bone = 0 };\n"));
    PURR_CHECK(times(text, "Box2D.AtBone;\n") == 2 && times(text, "Animator.Posed {") == 4);
    // A dynamic one is where its physics has it, said
    PURR_CHECK(times(said, "warning:") == 1);
    PURR_CHECK(has(said, "Root (\"Rag/Root\") has a BoxCollider2D on the bone \"Root\" of the PurrAnimator on Rag (\"Rag\"), which "
                         "doesn't follow the bone because its PurrRigidbody2D (on Root) is Dynamic, so physics moves it. Set its "
                         "Body Type to Kinematic, or move the PurrRigidbody2D to the animator's object or one above it"));
    unity_sources_free(&s);
}

// A 2D collider's Offset and size by a clip: the package moves its shape by the one, its object's own kind of collider by the
// other, both declared where no C# has them
PURR_TEST(unity_animators_play_what_their_clips_set_of_a_2d_collider)
{
    static const char *const gym[] = {
        NODE(60, "Fighter", ZERO, 0, "\n  - {fileID: 6101}", HAS(60, 2) HAS(60, 3)) ANIMATOR(60, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0") BODY2D(60, 1),
        NODE(61, "Fist", "{x: 0, y: 1, z: 0}", 6001, " []", HAS(61, 4)) BOX2D(61), NULL,
    };
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    write_scene("Arena.unity", "a41e0000000000000000000000000100", gym);
    write_export(PAIR, ".txt", PLAYS(CURVE(Jab, "BoxCollider2D", "m_Offset.y", "0", "1", "Fist") CURVE(Jab, "BoxCollider2D", "m_Size.x", "1", "2", "Fist")));
    PURR_CHECK(bake_saying(&s, said, sizeof said, 2));
    const char *text = text_of(&s, "Assets/Arena.unity"), *rows = text_of(&s, UNITY_ANIMATORS_PATH);
    PURR_CHECK(has(text, "sets = [Animator.SetByClip { curve = 0, thing = 0 }, Animator.SetByClip { curve = 1, thing = 1, rest = 1 }] };\n"));
    PURR_CHECK(has(text, "            UnityCollider2DShape;\n") && has(text, "            UnityBoxCollider2DShape") && has(text, "            Box2D.OffsetAt;\n"));
    PURR_CHECK(has(rows, "component UnityCollider2DShape\n") && has(rows, "component UnityBoxCollider2DShape\n"));
    PURR_CHECK(has(rows, "{ set.offset.y = Math.Clamp(value, -1000000, 1000000); }") && has(rows, "{ set.size.x = Math.Max(value, 0.0001); }"));
    PURR_CHECK(lacks(said, "warning"));
    unity_sources_free(&s);
}

#define CRATE "a41e0000000000000000000000000008" // Crate.fbx: a unit cube's eight corners, exported
#define CONVEX_CRATE "  m_IsTrigger: 0\n  m_Convex: 1\n  m_Mesh: {fileID: 4300000, guid: " CRATE ", type: 3}\n"

static const char *const forge[] = {
    // Smith: an animator on a kinematic body, a Convex MeshCollider on its hand; Anvil: one beside a box on its root,
    // half a metre up; Brute: one that isn't Convex on its hand
    NODE(40, "Smith", ZERO, 0, "\n  - {fileID: 4101}", HAS(40, 2) HAS(40, 3)) ANIMATOR(40, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0")
    "--- !u!114 &4003\nMonoBehaviour:\n  m_GameObject: {fileID: 4000}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 1\n",
    NODE(41, "Root", ZERO, 4001, "\n  - {fileID: 4201}", ""),
    NODE(42, "Hand", "{x: 0, y: 1, z: 0}", 4101, " []", HAS(42, 2))
    "--- !u!64 &4202\nMeshCollider:\n  m_GameObject: {fileID: 4200}\n  m_Enabled: 1\n" CONVEX_CRATE,
    NODE(43, "Anvil", "{x: 4, y: 0, z: 0}", 0, "\n  - {fileID: 4401}", HAS(43, 2) HAS(43, 3))
    ANIMATOR(43, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0")
    "--- !u!114 &4303\nMonoBehaviour:\n  m_GameObject: {fileID: 4300}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 1\n",
    NODE(44, "Root", "{x: 0, y: 0.5, z: 0}", 4301, " []", HAS(44, 2) HAS(44, 3))
    "--- !u!65 &4402\nBoxCollider:\n  m_GameObject: {fileID: 4400}\n  m_Enabled: 1\n  m_IsTrigger: 0\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n"
    "--- !u!64 &4403\nMeshCollider:\n  m_GameObject: {fileID: 4400}\n  m_Enabled: 1\n" CONVEX_CRATE,
    NODE(45, "Brute", "{x: 8, y: 0, z: 0}", 0, "\n  - {fileID: 4601}", HAS(45, 2) HAS(45, 3))
    ANIMATOR(45, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0")
    "--- !u!114 &4503\nMonoBehaviour:\n  m_GameObject: {fileID: 4500}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: 1\n",
    NODE(46, "Root", ZERO, 4501, "\n  - {fileID: 4701}", ""),
    NODE(47, "Hand", "{x: 0, y: 1, z: 0}", 4601, " []", HAS(47, 2))
    "--- !u!64 &4702\nMeshCollider:\n  m_GameObject: {fileID: 4700}\n  m_Enabled: 1\n"
    "  m_IsTrigger: 0\n  m_Convex: 0\n  m_Mesh: {fileID: 4300000, guid: " CRATE ", type: 3}\n",
    NULL,
};

// A Convex MeshCollider on a bone follows it: its hull cooked once in the bone's frame, where the scene has it, and
// moved where the bone is each tick (the HullCollider's move), alone or beside a box that follows. One that isn't Convex
// can't (the simulation's is static scenery, and Unity's refuses one on a body that isn't kinematic): an error at the
// object, with what to do
PURR_TEST(unity_animators_a_convex_mesh_follows_a_bone)
{
    make_project(FACTS(GOOD_NAMES, HITBOX ", " STEP ", " WAVE));
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_asset("Crate.fbx", CRATE, "Kaydara FBX Binary");
    static const float corners[24] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1};
    unsigned char bytes[24 + sizeof corners] = {0};
    memcpy(bytes, "PURRMESH", 8);
    const uint32_t words[4] = {1, 8, 0, 0};
    memcpy(bytes + 8, words, sizeof words);
    memcpy(bytes + 24, corners, sizeof corners);
    sys_mkdirs(SCRATCH "/Library/Purr/meshes");
    sys_write_file(SCRATCH "/Library/Purr/meshes/" CRATE "_4300000.mesh", (const char *)bytes, sizeof bytes);
    write_scene("Forge.unity", "a41e0000000000000000000000000103", forge);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(!bake_saying(&s, said, sizeof said, 1));
    PURR_CHECK(has(said, "Assets/Forge.unity: error: Hand (\"Brute/Root/Hand\") has a MeshCollider that isn't Convex "
                         "on the bone \"Root/Hand\" of the PurrAnimator on Brute (\"Brute\"), so it can't follow the "
                         "bone. Turn on Convex, or use a BoxCollider, SphereCollider or CapsuleCollider\n"));
    PURR_CHECK(times(said, "error:") == 1 && lacks(said, "Smith") && lacks(said, "Anvil"));
    PURR_CHECK(lacks(said, "a MeshCollider on a PurrRigidbody that isn't Convex"));
    const char *text = text_of(&s, "Assets/Forge.unity");
    // The hand's hull in the bone's frame, at the bone where the scene has it; the root's beside its box, which follows
    PURR_CHECK(has(text, "        Box3D.HullCollider { baked = UnityEngine.Meshes.M_" CRATE "_4300000, moveOffset = "
                         "float3(0, 1, 0) };\n"));
    PURR_CHECK(has(text, "        Animator.OnBone { animated = Smith, bone = 1, shape = Animator.BoneShape.Hull };\n"));
    PURR_CHECK(has(text, "        Box3D.HullCollider { baked = UnityEngine.Meshes.M_" CRATE "_4300000, moveOffset = "
                         "float3(0, 0.5, 0) };\n"));
    PURR_CHECK(has(text, "Animator.OnBone { animated = Anvil, bone = 0, size = float3(1, 1, 1) };\n"));
    PURR_CHECK(times(text, "OnBone {") == 2 && times(text, "Box3D.HullCollider {") == 2);
    unity_sources_free(&s);
}

// A script on the root, and its model's PurrAnimator on a child: the class's field set to the model is a reference to
// its entity, under the root's; the names its code uses are held to the controller of the animator each line means,
// the field's, what GetComponentInChildren finds or, where only the game knows, any the match plays
#define HERO_FACTS(requires, names) \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Brawler\", \"class\": \"Brawler\", " \
    "\"file\": \"Assets/Brawler.cs\", \"line\": 1, \"fields\": [{\"name\": \"model\", \"key\": \"model\", " \
    "\"kind\": \"state\", \"serialized\": true, \"shape\": 0}], \"requires\": [" requires "], \"methods\": [], " \
    "\"commands\": []}], \"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"PurrAnimator\"}], " \
    "\"animator\": [" names "]}\n"
#define NAME_ON(name, type, on, line) \
    "{\"class\": \"Brawler\", \"kind\": \"parameter\", \"name\": \"" name "\", \"type\": \"" type "\", \"layer\": -1, " \
    "\"on\": \"" on "\", \"at\": \"Assets/Brawler.cs:" line "\"}"
#define HERO(id, model, name, child) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: [" child "]\n  m_Father: {fileID: 0}\n" \
    "--- !u!114 &" #id "03\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " BRAWLER ", type: 3}\n  model: {fileID: " model "}\n"
#define MODEL(id, name, parent) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 1, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: " parent "}\n"

static void hero_scene(const char *facts, const char *const *parts)
{
    make_project(facts);
    sys_remove_tree(SCRATCH "/Assets/Arena.unity");
    sys_remove_tree(SCRATCH "/Assets/Arena.unity.meta");
    write_scene("Heroes.unity", "a41e0000000000000000000000000105", parts);
}

PURR_TEST(unity_animators_a_childs_animator_in_a_field)
{
    static const char *const heroes[] = {
        HERO(20, "2102", "Hero", "{fileID: 2101}"),
        MODEL(21, "Body", "2001") ANIMATOR(21, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
        NULL,
    };
    hero_scene(HERO_FACTS("", NAME_ON("Speed", "Float", "field model", "5") ", " NAME_ON("Speed", "Float", "under", "6") ", "
                              NAME_ON("Punch", "Trigger", "elsewhere", "7")), heroes);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(lacks(said, "error"));
    const char *text = text_of(&s, "Assets/Heroes.unity");
    PURR_CHECK(has(text, "model = Hero.Body"));
    PURR_CHECK(times(text, "Animator.Animated {") == 1);
    unity_sources_free(&s);

    // Each misspelled, said where the line is, once, and by the controller it means
    hero_scene(HERO_FACTS("", NAME_ON("Sped", "Float", "field model", "5") ", " NAME_ON("Speed", "Bool", "under", "6") ", "
                              NAME_ON("Kick", "Trigger", "elsewhere", "7") ", " NAME_ON("Spin", "Trigger", "above", "8")), heroes);
    PURR_CHECK(!bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(has(said, "Assets/Brawler.cs:5: error: Brawler uses the parameter \"Sped\", which isn't in the controller. It "
                         "has \"Speed\" and \"Punch\" (controller Assets/Fighter.controller, PurrAnimator on Body "
                         "(\"Hero/Body\") in Assets/Heroes.unity). Use one of those"));
    PURR_CHECK(has(said, "Assets/Brawler.cs:6: error: Brawler uses the parameter \"Speed\" as a Bool, but in the controller "
                         "it's a Float"));
    PURR_CHECK(has(said, "Assets/Brawler.cs:7: error: Brawler uses the parameter \"Kick\", which isn't in the controller. It "
                         "has \"Speed\" and \"Punch\". Use one of those"));
    PURR_CHECK(lacks(said, "Brawler.cs:8")); // (there is none above it: the code's own test, at run time)
    PURR_CHECK(times(said, "error:") == 3);
    unity_sources_free(&s);
}

// A bone some field is set to is where the pose has it (Animator.Posed), and so is every bone above it, by which its local
// place is Unity's; an object on a bone keeps its own place there, under the bone's entity. One with a body of its own is
// where its physics puts it. The hero's field, set to: the hand (a bone), then the muzzle on it
PURR_TEST(unity_animators_bones_code_names_are_the_poses)
{
#define BONES(model, on_hand) \
    HERO(20, model, "Hero", "{fileID: 2101}"), \
    NODE(21, "Body", ZERO, 2001, "\n  - {fileID: 2201}", HAS(21, 2)) ANIMATOR(21, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"), \
    NODE(22, "Root", ZERO, 2101, "\n  - {fileID: 2301}", ""), \
    NODE(23, "Hand", "{x: 0, y: 1, z: 0}", 2201, "\n  - {fileID: 2401}", "") on_hand, \
    NODE(24, "Muzzle", "{x: 0, y: 0, z: 2}", 2301, " []", "")
    static const char *const hand[] = {BONES("2301", ""), NULL}, *const muzzle[] = {BONES("2401", ""), NULL};
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Brawler\", \"class\": \"Brawler\", "
        "\"file\": \"Assets/Brawler.cs\", \"line\": 1, \"fields\": [{\"name\": \"model\", \"key\": \"model\", "
        "\"kind\": \"state\", \"serialized\": true, \"shape\": 0}], \"requires\": [], \"methods\": [], "
        "\"commands\": []}], \"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\"}], \"animator\": []}\n";
    unity_sources s;
    static char said[32768];
    hero_scene(facts, hand);
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    const char *text = text_of(&s, "Assets/Heroes.unity");
    PURR_CHECK(has(text, "model = Hero.Body.Root.Hand"));
    PURR_CHECK(has(text, "Animator.Posed { animated = Hero.Body, above = Hero.Body, bone = 0 };\n"));
    PURR_CHECK(has(text, "Animator.Posed { animated = Hero.Body, above = Hero.Body.Root, bone = 1, under = 0 };\n"));
    PURR_CHECK(times(text, "Animator.Posed {") == 2 && lacks(text, "entity Muzzle"));
    unity_sources_free(&s);

    hero_scene(facts, muzzle);
    PURR_CHECK(bake_saying(&s, said, sizeof said, false));
    text = text_of(&s, "Assets/Heroes.unity");
    PURR_CHECK(has(text, "model = Hero.Body.Root.Hand.Muzzle"));
    PURR_CHECK(has(text, "localPosition = float3(0, 0, 2)")); // On the hand, not on the model
    PURR_CHECK(times(text, "Animator.Posed {") == 2);
    unity_sources_free(&s);
#undef BONES
}

// A class whose code asks its own object for a PurrAnimator, on a root whose model has it: the error names the one there
// is and the line that reaches it; and a field set to an object with none
PURR_TEST(unity_animators_a_root_with_none_is_told_of_its_models)
{
    static const char *const heroes[] = {
        HERO(20, "0", "Hero", "{fileID: 2101}"),
        MODEL(21, "Body", "2001") ANIMATOR(21, "1", FIGHTER_CONTROLLER, FIGHTER_AVATAR, "0"),
        HERO(22, "0", "Lone", ""),
        NULL,
    };
    hero_scene(HERO_FACTS("\"Animator.Animated\"", ""), heroes);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(!bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(has(said, "Assets/Heroes.unity: error: Hero (\"Hero\") has Brawler, which needs a PurrAnimator on the same "
                         "object. The one on Body (\"Hero/Body\") is on another object. To use it, write "
                         "`GetComponentInChildren<PurrAnimator>()`, or keep it in a `public PurrAnimator` field set in the "
                         "Inspector\n"));
    PURR_CHECK(has(said, "Assets/Heroes.unity: error: Lone (\"Lone\") has Brawler, which needs a PurrAnimator on the same "
                         "object. Add a PurrAnimator to it. If it's on another object, like the model, keep it in a "
                         "`public PurrAnimator` field set in the Inspector\n"));
    PURR_CHECK(lacks(said, "Animator.Animated"));
    unity_sources_free(&s);

    static const char *const wrong[] = {HERO(20, "2101", "Hero", "{fileID: 2101}"), MODEL(21, "Body", "2001"), NULL};
    hero_scene(HERO_FACTS("", ""), wrong);
    PURR_CHECK(!bake_saying(&s, said, sizeof said, false));
    PURR_CHECK(has(said, "model is set to Body, which has no PurrAnimator. Add PurrAnimator to Body, or set the field to an "
                         "object that has it\n"));
    unity_sources_free(&s);
}
