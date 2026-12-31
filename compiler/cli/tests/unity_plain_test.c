// The plain GameObjects above the match's objects, baked (unity_plain.inc): those with nothing of the match on them, which
// are entities with their place where code asks what depends on it, and folded into what is under them everywhere else.
//
// The scenes and prefabs are written by hand here, with the facts of the C# that asks.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr_test.h"
#include "sys.h"
#include "unity_assets.h"

#define CRATE_GUID "7e57000000000000000000000000cafe"
#define HOOK_GUID "7e57000000000000000000000000f00f"
#define ROOM "Assets/Room.unity"

// One class's facts, and its assembly's
#define A_CLASS(name, asked) \
    "    { \"name\": \"" name "\", \"class\": \"" name "\", \"file\": \"Assets/Scripts/" name ".cs\", \"line\": 4, \"transform\": false,\n" \
    "      \"fields\": [],\n" asked "      \"requires\": [], \"methods\": [], \"commands\": [] }"
#define FACTS(crate, hook, of_any) \
    "{ \"version\": 1, \"assembly\": \"Game\",\n  \"identities\": [\n" A_CLASS("Crate", crate) ",\n" A_CLASS("Hook", hook) "\n  ],\n" \
    "  \"shapes\": [],\n  \"enums\": []" of_any " }\n"

// A GameObject: its place, turn and scale as Unity writes them, and what is under it
#define UPRIGHT "x: 0, y: 0, z: 0, w: 1"
#define TURNED "x: 0, y: 0.70710677, z: 0, w: 0.70710677" // A quarter turn about y
#define TILTED "x: 0, y: 0.38268343, z: 0, w: 0.92387953" // ...and half of one
#define ONE "x: 1, y: 1, z: 1"
#define OBJECT(id, name, tag, more, at, turn, scale, children, father) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" more \
    "  m_Name: " name "\n  m_TagString: " tag "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {" turn "}\n" \
    "  m_LocalPosition: {" at "}\n  m_LocalScale: {" scale "}\n  m_Children:" children "\n  m_Father: {fileID: " father "}\n"
#define PLAIN(id, name, at, turn, scale, children, father) OBJECT(id, name, "Untagged", "", at, turn, scale, children, father)
#define SCRIPTED(id, name, guid, at, turn, scale, children, father) \
    OBJECT(id, name, "Untagged", "  - component: {fileID: " #id "02}\n", at, turn, scale, children, father) \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n"
#define ROOTS(roots) "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:" roots "\n"
#define YAML "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"

static void put(const char *path, const char *text)
{
    char full[1024];
    snprintf(full, sizeof full, "%s/%s", PURR_UNITY_SCRATCH, path);
    PURR_CHECK(sys_write_text(full, text));
}

// A project of one scene, and its bake's text of that scene (NULL: it has none)
static const char *bake(const char *facts, const char *scene, unity_sources *s)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    put(UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    put("Assets/Scripts/Crate.cs.meta", "fileFormatVersion: 2\nguid: " CRATE_GUID "\n");
    put("Assets/Scripts/Hook.cs.meta", "fileFormatVersion: 2\nguid: " HOOK_GUID "\n");
    put(ROOM, scene);
    put(ROOM ".meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    memset(s, 0, sizeof *s);
    if (!unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, s)) return NULL;
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, ROOM) == 0) return s->items[i].text;
    }
    return NULL;
}

static bool has(const char *in, const char *what)
{
    return in && strstr(in, what);
}

// What a bake says of a project's scene: `there`, and none of `gone` in its entities (what numbers them names more)
static bool bakes(const char *facts, const char *scene, const char *there, const char *gone)
{
    unity_sources s;
    const char *room = bake(facts, scene, &s);
    const char *entities = room ? strstr(room, "UnityEngine.Source {") : NULL;
    const bool right = has(room, there) && (!gone || (entities && !strstr(entities, gone)));
    if (!right) fprintf(stderr, "expected\n%s\nwithout \"%s\", got\n%s\n", there, gone ? gone : "", room ? room : "nothing");
    unity_sources_free(&s);
    return right;
}

#define ASKS_PLACE "      \"localPlace\": true,\n"
#define ASKS_ABOVE "      \"above\": true,\n"
#define ASKS_SIBLINGS "      \"siblings\": true,\n"

// Shelf, plain and moved, over a Crate at 1, 2, 3
#define SHELF \
    YAML PLAIN(1, "Shelf", "x: 10, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 201}", "0") \
    SCRIPTED(2, "Box", CRATE_GUID, "x: 1, y: 2, z: 3", UPRIGHT, ONE, " []", "101") ROOTS("\n  - {fileID: 101}")
#define FOLDED \
    "    entity Box // Box\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n" \
    "        offered Transform { localPosition = float3(11, 2, 3), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n"
#define UNDER_SHELF \
    "    entity Shelf // Shelf\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n" \
    "        offered Transform { localPosition = float3(10, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n" \
    "        entity Box // Box\n        {\n            UnityEngine.Source { asset = 0, node = 2 };\n" \
    "            offered Transform { localPosition = float3(1, 2, 3), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n"

// A moved parent is an entity where its object's class asks a local place, or any object may be asked one, and folded
// where nothing does, or another class does
PURR_TEST(unity_plain_a_moved_parent_where_a_local_place_is_asked)
{
    PURR_CHECK(bakes(FACTS("", "", ""), SHELF, FOLDED, "Shelf"));
    PURR_CHECK(bakes(FACTS("", ASKS_PLACE, ""), SHELF, FOLDED, "Shelf"));
    PURR_CHECK(bakes(FACTS(ASKS_PLACE, "", ""), SHELF, UNDER_SHELF, NULL));
    PURR_CHECK(bakes(FACTS("", "", ", \"localPlaceOfAny\": true"), SHELF, UNDER_SHELF, NULL));
    // The map says which node it is and where, and that no code names it
    unity_sources s;
    bake(FACTS(ASKS_PLACE, "", ""), SHELF, &s);
    PURR_CHECK(has(s.map, "\"nodes\": [\"\", \"Shelf\", \"Shelf/Box\"], \"plain\": [1], \"plainPlaces\": [10, 0, 0, 0, 0, 0, 1, 1, 1, 1]}"));
    PURR_CHECK(s.objects && !strstr(s.objects, "{\"path\": \"Shelf\""));
    unity_sources_free(&s);
    bake(FACTS("", "", ""), SHELF, &s);
    PURR_CHECK(has(s.map, "\"nodes\": [\"\", \"Shelf/Box\"]}") && !strstr(s.map, "plain"));
    unity_sources_free(&s);
}

// One at zero is the same folded, so only what names it makes it an entity: `transform.parent`, and a place among siblings
PURR_TEST(unity_plain_a_parent_that_places_nothing)
{
#define GROUP \
    YAML PLAIN(1, "Group", "x: 0, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 201}", "0") \
    SCRIPTED(2, "Box", CRATE_GUID, "x: 1, y: 2, z: 3", UPRIGHT, ONE, " []", "101") \
    PLAIN(3, "Shed", "x: 0, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 401}", "0") \
    SCRIPTED(4, "Pin", HOOK_GUID, "x: 0, y: 0, z: 0", UPRIGHT, ONE, " []", "301") \
    PLAIN(5, "Lone", "x: 5, y: 0, z: 0", UPRIGHT, ONE, " []", "0") ROOTS("\n  - {fileID: 101}\n  - {fileID: 301}\n  - {fileID: 501}")
    PURR_CHECK(bakes(FACTS(ASKS_PLACE, "", ""), GROUP, "    entity Box // Box\n", "Group"));
    PURR_CHECK(bakes(FACTS(ASKS_ABOVE, "", ""), GROUP, "    entity Group // Group\n", "Shed"));
    PURR_CHECK(bakes(FACTS("", "", ", \"aboveOfAny\": true"), GROUP, "    entity Shed // Shed\n", "Lone"));
    // A sibling is one of those beside Box, under Group: and Group is one of those beside it, with Shed, which holds a Pin
    PURR_CHECK(bakes(FACTS(ASKS_SIBLINGS, "", ""), GROUP, "    entity Group // Group\n", "Lone"));
    unity_sources s;
    bake(FACTS(ASKS_ABOVE, "", ""), GROUP, &s);
    PURR_CHECK(has(s.map, "\"plain\": [1], \"plainPlaces\": [0, 0, 0, 0, 0, 0, 1, 1, 1, 1], \"plainReached\": [1]}"));
    PURR_CHECK(has(s.objects, "{\"path\": \"Group\", \"entity\": true, \"transform\": true, \"why\": [\"above\"]"));
    unity_sources_free(&s);
}

// Each of several: only those with a place of their own for a local place, all of them where one is named, up to the top
PURR_TEST(unity_plain_several_above)
{
#define DEEP \
    YAML PLAIN(1, "Yard", "x: 0, y: 0, z: 5", UPRIGHT, ONE, "\n  - {fileID: 201}", "0") \
    PLAIN(2, "Row", "x: 0, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 301}", "101") \
    PLAIN(3, "Shelf", "x: 0, y: 0, z: 0", TURNED, "x: 2, y: 2, z: 2", "\n  - {fileID: 401}", "201") \
    SCRIPTED(4, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 501}", "301") \
    PLAIN(5, "Arm", "x: 0, y: 1, z: 0", UPRIGHT, ONE, "\n  - {fileID: 601}", "401") \
    SCRIPTED(6, "Pin", HOOK_GUID, "x: 0, y: 1, z: 0", UPRIGHT, ONE, " []", "501") ROOTS("\n  - {fileID: 101}")
    // Arm is between two entities, and Pin's class asks nothing: it stays folded into Pin
    PURR_CHECK(bakes(FACTS(ASKS_PLACE, "", ""), DEEP,
        "        entity Shelf // Shelf\n        {\n            UnityEngine.Source { asset = 0, node = 2 };\n"
        "            offered Transform { localPosition = float3(0, 0, 0), localRotation = quaternion(0, 0.70710677, 0, 0.70710677), localScale = float3(2, 2, 2) };\n"
        "            entity Box // Box\n            {\n                UnityEngine.Source { asset = 0, node = 3 };\n"
        "                offered Transform { localPosition = float3(1, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n"
        "                Crate;\n                entity Pin // Pin\n                {\n                    UnityEngine.Source { asset = 0, node = 4 };\n"
        "                    offered Transform { localPosition = float3(0, 2, 0),", "Row"));
    // Pin's does: Arm alone, and what is above Box is folded into it
    PURR_CHECK(bakes(FACTS("", ASKS_PLACE, ""), DEEP, "        entity Arm // Arm\n", "Shelf"));
    // Pin's names what is above it: every one, those above Box too
    PURR_CHECK(bakes(FACTS("", ASKS_ABOVE, ""), DEEP, "        entity Row // Row\n        {\n", NULL));
    PURR_CHECK(bakes(FACTS("", ASKS_ABOVE, ""), DEEP, "                    entity Arm // Arm\n", NULL));
}

// One sized to nothing stays folded with all above it up to an entity, and a flipped one is as any other
PURR_TEST(unity_plain_of_no_size_stays_folded)
{
#define SIZED(scale) \
    YAML PLAIN(1, "Yard", "x: 0, y: 0, z: 5", UPRIGHT, ONE, "\n  - {fileID: 201}", "0") \
    PLAIN(2, "Shelf", "x: 1, y: 0, z: 0", UPRIGHT, scale, "\n  - {fileID: 301}", "101") \
    SCRIPTED(3, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", UPRIGHT, ONE, " []", "201") ROOTS("\n  - {fileID: 101}")
    PURR_CHECK(bakes(FACTS(ASKS_PLACE, "", ""), SIZED("x: 2, y: 1, z: 1"), "        entity Shelf // Shelf\n", NULL));
    PURR_CHECK(bakes(FACTS(ASKS_PLACE ASKS_ABOVE, "", ""), SIZED("x: -1, y: 1, z: 1"), "        entity Shelf // Shelf\n", NULL));
    PURR_CHECK(bakes(FACTS(ASKS_PLACE, "", ""), SIZED("x: 0, y: 0, z: 0"), "        entity Box // Box\n", "Shelf"));
}

// What folding can't have as a place, a turn and a scale is an entity whatever is asked: an uneven scale over a turn. One
// over a quarter turn is too, whose axes trade places; one over what isn't turned is folded
PURR_TEST(unity_plain_uneven_over_a_turn)
{
#define UNEVEN(turn) \
    YAML PLAIN(1, "Shelf", "x: 0, y: 0, z: 0", UPRIGHT, "x: 1, y: 1, z: 3", "\n  - {fileID: 201}", "0") \
    SCRIPTED(2, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", turn, ONE, " []", "101") ROOTS("\n  - {fileID: 101}")
    PURR_CHECK(bakes(FACTS("", "", ""), UNEVEN(UPRIGHT), "localScale = float3(1, 1, 3)", "Shelf"));
    PURR_CHECK(bakes(FACTS("", "", ""), UNEVEN(TILTED), "    entity Shelf // Shelf\n", NULL));
    PURR_CHECK(bakes(FACTS("", "", ""), UNEVEN(TURNED), "    entity Shelf // Shelf\n", NULL));
}

// ...and so are a turned one in an uneven one, over an entity, and an uneven one over a turned object of the match with another
// under it, where what is above an entity has no turn its matrix tells
PURR_TEST(unity_plain_turned_in_an_uneven_one)
{
#define SKEWED(scale, turn) \
    YAML PLAIN(1, "Shelf", "x: 0, y: 0, z: 0", UPRIGHT, scale, "\n  - {fileID: 201}", "0") \
    PLAIN(2, "Row", "x: 0, y: 0, z: 5", UPRIGHT, ONE, "\n  - {fileID: 301}\n  - {fileID: 501}", "101") \
    PLAIN(3, "Tray", "x: 1, y: 0, z: 0", turn, ONE, "\n  - {fileID: 401}", "201") \
    SCRIPTED(4, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", UPRIGHT, ONE, " []", "301") \
    PLAIN(5, "Sign", "x: 1, y: 0, z: 0", TILTED, ONE, " []", "201") ROOTS("\n  - {fileID: 101}")
#define WIDE "x: 1, y: 1, z: 3"
    static const char *const all = FACTS(ASKS_PLACE ASKS_ABOVE, "", "");
    // (The Sign has nothing of the match in it)
    PURR_CHECK(bakes(all, SKEWED(WIDE, TILTED), "            entity Tray // Tray\n", "Sign"));
    PURR_CHECK(bakes(all, SKEWED(WIDE, UPRIGHT), "            entity Tray // Tray\n", "Sign"));
#define OVER_A_TURN(turn) \
    YAML PLAIN(1, "Shelf", "x: 1, y: 0, z: 0", UPRIGHT, WIDE, "\n  - {fileID: 201}", "0") \
    SCRIPTED(2, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", turn, ONE, "\n  - {fileID: 301}", "101") \
    SCRIPTED(3, "Pin", HOOK_GUID, "x: 0, y: 1, z: 0", UPRIGHT, ONE, " []", "201") ROOTS("\n  - {fileID: 101}")
    PURR_CHECK(bakes(all, OVER_A_TURN(TILTED), "    entity Shelf // Shelf\n", NULL));
    PURR_CHECK(bakes(all, OVER_A_TURN(UPRIGHT), "    entity Shelf // Shelf\n", NULL));
}

// What code reaches through one it can name: its other children, where code asks an object's
PURR_TEST(unity_plain_children_of_one_that_is_named)
{
#define FAMILY \
    YAML PLAIN(1, "Shelf", "x: 1, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 201}\n  - {fileID: 301}", "0") \
    SCRIPTED(2, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", UPRIGHT, ONE, " []", "101") \
    PLAIN(3, "Mark", "x: 2, y: 0, z: 0", UPRIGHT, ONE, " []", "101") ROOTS("\n  - {fileID: 101}")
    PURR_CHECK(bakes(FACTS(ASKS_ABOVE, "", ""), FAMILY, "    entity Shelf // Shelf\n", "Mark"));
    PURR_CHECK(bakes(FACTS(ASKS_ABOVE, "", ", \"childrenOfAny\": true"), FAMILY, "        entity Mark // Mark\n", NULL));
    // Asked of any object, and none can name Shelf: Mark is under none that can be asked
    PURR_CHECK(bakes(FACTS(ASKS_PLACE, "", ", \"childrenOfAny\": true"), FAMILY, "    entity Shelf // Shelf\n", "Mark"));
}

// One with a tag the code names is found by it, whatever else is asked
PURR_TEST(unity_plain_tagged)
{
#define MARKED \
    YAML OBJECT(1, "Shelf", "Rack", "", "x: 1, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 201}", "0") \
    SCRIPTED(2, "Box", CRATE_GUID, "x: 1, y: 0, z: 0", UPRIGHT, ONE, " []", "101") ROOTS("\n  - {fileID: 101}")
    PURR_CHECK(bakes(FACTS("", "", ""), MARKED, "    entity Box // Box\n", "Shelf"));
    PURR_CHECK(bakes(FACTS("", "", ", \"tags\": [{ \"tag\": \"Rack\", \"name\": \"Rack\" }]"), MARKED,
        "    entity Shelf // Shelf\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n        UnityEngine.Tags.Rack;\n", NULL));
}

// A place a PurrEntity says is under its parent, as what the file says is
PURR_TEST(unity_plain_a_place_a_purr_entity_says)
{
#define SAID(values) \
    YAML PLAIN(1, "Shelf", "x: 10, y: 0, z: 0", UPRIGHT, ONE, "\n  - {fileID: 201}", "0") \
    OBJECT(2, "Box", "Untagged", "  - component: {fileID: 202}\n", "x: 1, y: 2, z: 3", UPRIGHT, ONE, " []", "101") \
    "--- !u!114 &202\nMonoBehaviour:\n  m_GameObject: {fileID: 200}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID \
    ", type: 3}\n  components:\n  - type: Transform\n    values: " values "\n  references: []\n" ROOTS("\n  - {fileID: 101}")
    PURR_CHECK(bakes(FACTS("", "", ""), SAID(""), "        Transform { localPosition = float3(11, 2, 3),", "Shelf"));
    PURR_CHECK(bakes(FACTS("", "", ""), SAID("localPosition = float3(4, 0, 0)"), "            Transform { localPosition = float3(4, 0, 0),", "float3(14"));
}
