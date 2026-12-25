// An object this machine's own code turns off (a [View]'s `stickUp.SetActive(raised)`), baked (unity_hides.inc):
// the class's facts name the field (`hides`), the Inspector says which object is in it,
// and where that object, or one under it, has a collider that goes on touching in the match, the build says so. Nothing
// is baked another way for it.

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
static bool bake_saying(const char *assets, const unity_package *packages, const int count, unity_sources *s,
                        char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(assets, packages, count, s);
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
    char *root = path_join(PURR_UNITY_HIDES_SCRATCH, name);
    sys_remove_tree(root);
    sys_mkdirs(root);
    return root;
}

// ---- A player with two sticks, and a yard it is in ----

#define RACKET_GUID "7e57000000000000000000000000cafe" // The script's on Player: Racket's, or its BigRacket's...
#define ABOVE_GUID "7e57000000000000000000000000ab0e"  // ...and then Racket's own
#define STICK_GUID "7e570000000000000000000000005afe"
#define PLAYER_GUID "7e570000000000000000000000000001"
#define YARD_GUID "7e570000000000000000000000000002"
#define YAML_HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"

// The game's facts: Racket, whose fields' facts end as each says (`hides` and the like, or "") but for `rival`, the
// match's; and Stick, whose own say `stick`. `base` where Racket's script is a class derived from it, BigRacket
typedef struct game {
    const char *up, *glow, *poses, *stick;
    bool base;
} game;

static void facts(const char *root, const game g)
{
    char text[4096];
    snprintf(text, sizeof text,
             "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
             "{\"name\": \"Racket\", \"class\": \"Racket\", \"file\": \"Assets/Scripts/Racket.cs\", \"line\": 4, \"fields\": ["
             "{\"name\": \"stickUp\", \"key\": \"stickUp\", \"formerly\": [\"up\"], \"kind\": \"unity\", \"serialized\": true%s}, "
             "{\"name\": \"glow\", \"key\": \"glow\", \"kind\": \"unity\", \"serialized\": true%s}, "
             "{\"name\": \"poses\", \"key\": \"poses\", \"kind\": \"unity\", \"serialized\": true%s}, "
             "{\"name\": \"rival\", \"key\": \"rival\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}], "
             "\"requires\": [], \"methods\": [], \"commands\": []}, "
             "%s"
             "{\"name\": \"Stick\", \"class\": \"Stick\", \"file\": \"Assets/Scripts/Stick.cs\", \"line\": 4, \"fields\": [], "
             "\"requires\": [%s], \"methods\": [], \"commands\": []}], "
             "\"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\"}], \"enums\": []}\n",
             g.up, g.glow, g.poses,
             g.base ? "{\"name\": \"BigRacket\", \"class\": \"BigRacket\", \"base\": \"Racket\", \"file\": \"Assets/Scripts/BigRacket.cs\", "
                      "\"line\": 4, \"fields\": [], \"requires\": [], \"methods\": [], \"commands\": []}, " : "",
             g.stick);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, text);
    put(root, "Assets/Scripts/Racket.cs.meta", g.base ? "fileFormatVersion: 2\nguid: " ABOVE_GUID "\n"
                                                      : "fileFormatVersion: 2\nguid: " RACKET_GUID "\n");
    if (g.base) put(root, "Assets/Scripts/BigRacket.cs.meta", "fileFormatVersion: 2\nguid: " RACKET_GUID "\n");
    put(root, "Assets/Scripts/Stick.cs.meta", "fileFormatVersion: 2\nguid: " STICK_GUID "\n");
}

// Object `id`00, its Transform `id`01 under `father` with `children`, and its other components' lines
#define AN_OBJECT(id, name, active, components, children, father)                                                      \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" components                 \
    "  m_Name: " name "\n  m_IsActive: " active "\n"                                                                   \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n"              \
    "  m_Father: {fileID: " father "}\n"
#define A_COMPONENT(id) "  - component: {fileID: " #id "}\n"
#define A_SCRIPT(id, object, guid)                                                                                     \
    "--- !u!114 &" #id "\nMonoBehaviour:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n"                       \
    "  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n"

// A box on `object`, 2D's where `flat`, ticked in the Inspector where `on`
static const char *box(char *out, const size_t size, const int id, const int object, const bool flat, const bool on)
{
    if (flat) {
        snprintf(out, size, "--- !u!61 &%d\nBoxCollider2D:\n  m_GameObject: {fileID: %d}\n  m_Enabled: %d\n  m_Density: 1\n"
                            "  m_IsTrigger: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n", id, object, on);
    } else {
        snprintf(out, size, "--- !u!65 &%d\nBoxCollider:\n  m_GameObject: {fileID: %d}\n  m_IsTrigger: 0\n  m_Enabled: %d\n"
                            "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n", id, object, on);
    }
    return out;
}

// What `glow` is: the object of that name, or another by its own object or by a component of it
typedef enum glow_is { GLOW = 500, PLAYER_ITSELF = 100, STICK_UPS_TRANSFORM = 201, STICK_UPS_RENDERER = 205 } glow_is;
typedef enum glow_has { NO_CONTROLLER, CONTROLLER, CONTROLLER_OFF } glow_has;

// What the Inspector has of the two sticks: StickUp's box, its object, and whether a Stick is on it; whether the Player
// has a box of its own; what `glow` is (Glow, where it's 0), and whether Glow has a CharacterController and a Stick
typedef struct sticks {
    bool flat, box_off, object_off, simulated, player_box;
    glow_is glow;
    glow_has controller;
} sticks;

// Player, a body with a Racket, and under it StickUp with a renderer and a box, StickDown with no box and Blade under it
// with one, and Glow, with no collider at all. Racket's `stickUp` is StickUp, `glow` Glow, `poses` Glow and StickDown, and
// `rival` Blade
static void player_prefab(const char *root, const sticks s)
{
    char player[512], up[512], blade[512], controller[1024], text[8192];
    box(player, sizeof player, 104, 100, s.flat, true);
    snprintf(controller, sizeof controller,
             "--- !u!143 &503\nCharacterController:\n  m_GameObject: {fileID: 500}\n  m_Enabled: %d\n  m_Height: 2\n"
             "  m_Radius: 0.5\n  m_SlopeLimit: 45\n  m_StepOffset: 0.3\n  m_SkinWidth: 0.08\n  m_MinMoveDistance: 0.001\n"
             "  m_Center: {x: 0, y: 0, z: 0}\n" A_SCRIPT(504, 500, STICK_GUID), s.controller == CONTROLLER);
    box(up, sizeof up, 203, 200, s.flat, !s.box_off);
    box(blade, sizeof blade, 403, 400, s.flat, true);
    snprintf(text, sizeof text, "%s"
             AN_OBJECT(1, "Player", "1", A_COMPONENT(102) A_COMPONENT(103) "%s",
                       "\n  - {fileID: 201}\n  - {fileID: 301}\n  - {fileID: 501}", "0")
             "%s%s"
             A_SCRIPT(103, 100, RACKET_GUID)
             "  stickUp: {fileID: 200}\n  glow: {fileID: %d}\n  poses:\n  - {fileID: 500}\n  - {fileID: 300}\n  rival: {fileID: 400}\n"
             AN_OBJECT(2, "StickUp", "%d", A_COMPONENT(203) A_COMPONENT(205) "%s", " []", "101") "%s%s"
             "--- !u!23 &205\nMeshRenderer:\n  m_GameObject: {fileID: 200}\n  m_Enabled: 1\n"
             AN_OBJECT(3, "StickDown", "1", "", "\n  - {fileID: 401}", "101")
             AN_OBJECT(4, "Blade", "1", A_COMPONENT(403), " []", "301") "%s"
             AN_OBJECT(5, "Glow", "1", "%s", " []", "101") "%s",
             YAML_HEAD, s.player_box ? A_COMPONENT(104) : "",
             s.flat ? "--- !u!114 &102\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 1\n"
                    : "--- !u!114 &102\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n",
             s.player_box ? player : "", s.glow ? (int)s.glow : (int)GLOW, s.simulated ? A_COMPONENT(204) : "", !s.object_off, up, s.simulated ? A_SCRIPT(204, 200, STICK_GUID) : "", blade,
             s.controller ? A_COMPONENT(503) A_COMPONENT(504) : "", s.controller ? controller : "");
    put(root, "Assets/Player.prefab", text);
    put(root, "Assets/Player.prefab.meta", "fileFormatVersion: 2\nguid: " PLAYER_GUID "\n");
}

#define SAYS(file, object, field, touching)                                                                            \
    file ": warning: " object "'s Racket." field " can be turned off outside simulated code, but the simulation still "    \
    "collides with " touching ". Turn off the object and its collider in a simulated class on it, or turn off only its "  \
    "Renderer to keep the collider\n"
#define PLAYER_SAYS(field, touching) SAYS("Assets/Player.prefab", "Player (\"\")", field, touching)
#define PLAYER_SAYS_UP PLAYER_SAYS("stickUp", "StickUp")
#define PLAYER_SAYS_POSES PLAYER_SAYS("poses", "Blade")
#define YARD_SAYS(object, field, touching) SAYS("Assets/Yard.unity", object " (\"" object "\")", field, touching)
#define HIDES_ONE ", \"hides\": \"object\""
#define HIDES_ALL ", \"hides\": \"list\""

static const game HIDING = {HIDES_ONE, HIDES_ONE, HIDES_ALL, "", false};
static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};

// Whether the bake of `root` says `expected` and nothing else, printing what it said where it doesn't
static bool bakes_saying(const char *root, const char *expected)
{
    static char said[8192];
    char *assets = path_join(root, "Assets");
    unity_sources s = {0};
    const bool read = bake_saying(assets, packages, 2, &s, said, sizeof said);
    unity_sources_free(&s);
    free(assets);
    if (read && strcmp(said, expected) == 0) return true;
    printf("    the bake said:\n%s\n    not:\n%s\n", said, expected);
    return false;
}

// StickUp's box and Blade's, under StickDown, go on touching in the match where Racket's [View] turns the sticks off,
// so each field is said once, in 3D and in 2D; Glow has no collider and is said nothing of. Said too of a class's field
// where the script on the object is one derived from it, and of the prefab's own root. Nothing is said where the facts
// name no field
PURR_TEST(unity_a_collider_on_what_a_view_hides_is_said)
{
    char *root = scratch("said");
    for (int flat = 0; flat < 2; flat++) {
        player_prefab(root, (sticks){.flat = flat});
        facts(root, HIDING);
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS_POSES));
        game derived = HIDING;
        derived.base = true;
        facts(root, derived);
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS_POSES));
        facts(root, (game){"", "", "", "", false});
        PURR_CHECK(bakes_saying(root, ""));
        facts(root, HIDING);
        player_prefab(root, (sticks){.flat = flat, .player_box = true, .glow = PLAYER_ITSELF});
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS("glow", "Player") PLAYER_SAYS_POSES));
        // A field of a component's type, one the match has nothing of too, is its object
        player_prefab(root, (sticks){.flat = flat, .glow = STICK_UPS_TRANSFORM});
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS("glow", "StickUp") PLAYER_SAYS_POSES));
        player_prefab(root, (sticks){.flat = flat, .glow = STICK_UPS_RENDERER});
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS("glow", "StickUp") PLAYER_SAYS_POSES));
    }
    free(root);
}

// Nothing is said of a collider that isn't the match's (its box unticked, or its object saved off), nor of one whose
// object has a simulated class that turns it off and on, which is what the warning says to write
PURR_TEST(unity_a_collider_that_does_not_touch_on_what_a_view_hides_is_not_said)
{
    char *root = scratch("silent");
    for (int flat = 0; flat < 2; flat++) {
        facts(root, HIDING);
        player_prefab(root, (sticks){.flat = flat, .box_off = true});
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_POSES));
        player_prefab(root, (sticks){.flat = flat, .object_off = true});
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_POSES));
        player_prefab(root, (sticks){.flat = flat, .simulated = true});
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS_POSES)); // (a Stick that does nothing with it)
        game switched = HIDING;
        switched.stick = flat ? "\"Box2D.CollisionFilter\"" : "], \"switchesColliders\": true, \"commands\": [";
        facts(root, switched);
        PURR_CHECK(bakes_saying(root, PLAYER_SAYS_POSES));
    }
    free(root);
}

// Yard, a scene of four of the prefab and a Crate with a box: One as the prefab has it; Two with the Crate in each field,
// by `stickUp`'s name before it was renamed, and a list said to be longer than it is; Three with the Crate in a list made
// shorter, whose item Unity leaves in the file, and the renderer of its own StickUp in `glow`; and Four with a box on Glow
static void yard_scene(const char *root)
{
#define AN_INSTANCE(id, changes)                                                                                       \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:"  \
    changes "\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " PLAYER_GUID ", type: 3}\n"
#define A_CHANGE(of, path, value, object)                                                                              \
    "\n    - target: {fileID: " #of ", guid: " PLAYER_GUID ", type: 3}\n"                                              \
    "      propertyPath: " path "\n      value: " value "\n      objectReference: {fileID: " #object "}"
#define A_NAME(name) A_CHANGE(100, "m_Name", name, 0)
#define A_STRIPPED(kind, id, of, instance)                                                                             \
    "--- !u!" kind " &" #id " stripped\nObject:\n  m_CorrespondingSourceObject: {fileID: " #of ", guid: " PLAYER_GUID     \
    ", type: 3}\n  m_PrefabInstance: {fileID: " #instance "}\n  m_PrefabAsset: {fileID: 0}\n"
    char crate[512], glow[512], text[16384];
    box(crate, sizeof crate, 603, 600, false, true);
    box(glow, sizeof glow, 1002, 1001, false, true);
    snprintf(text, sizeof text, "%s"
             AN_OBJECT(6, "Crate", "1", A_COMPONENT(603), " []", "0") "%s"
             AN_INSTANCE(700, A_NAME("One"))
             AN_INSTANCE(800, A_NAME("Two") A_CHANGE(103, "up", "", 600) A_CHANGE(103, "poses.Array.data[0]", "", 600)
                              A_CHANGE(103, "poses.Array.size", "2147483647", 0) A_CHANGE(103, "rival", "", 600))
             AN_INSTANCE(900, A_NAME("Three") A_CHANGE(103, "poses.Array.size", "1", 0) A_CHANGE(103, "poses.Array.data[1]", "", 600)
                              A_CHANGE(103, "glow", "", 901))
             A_STRIPPED("23", 901, 205, 900)
             AN_INSTANCE(1000, A_NAME("Four"))
             A_STRIPPED("1", 1001, 500, 1000) "%s"
             "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 601}\n  - {fileID: 700}\n"
             "  - {fileID: 800}\n  - {fileID: 900}\n  - {fileID: 1000}\n", YAML_HEAD, crate, glow);
#undef A_STRIPPED
#undef A_NAME
#undef A_CHANGE
#undef AN_INSTANCE
    put(root, "Assets/Yard.unity", text);
    put(root, "Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: " YARD_GUID "\n");
}

// A CharacterController touches too, but where it is off, or its object has a simulated class that turns it off and on
PURR_TEST(unity_a_controller_on_what_a_view_hides_is_said)
{
    char *root = scratch("controller");
    facts(root, HIDING);
    player_prefab(root, (sticks){.controller = CONTROLLER});
    PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS("glow", "Glow") PLAYER_SAYS("poses", "Glow")));
    game switched = HIDING;
    switched.stick = "], \"switchesController\": true, \"commands\": [";
    facts(root, switched);
    PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS_POSES));
    facts(root, HIDING);
    player_prefab(root, (sticks){.controller = CONTROLLER_OFF});
    PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS_POSES));
    free(root);
}

// A scene's instance as the prefab has it says nothing again: the prefab has said it. One whose Inspector puts an object
// of the scene's in the prefab's field, or a collider on an object in one, says that, at the scene; but not a list's item past
// its end
PURR_TEST(unity_a_collider_a_scene_puts_where_a_view_hides_is_said_there)
{
    char *root = scratch("scene");
    facts(root, HIDING);
    player_prefab(root, (sticks){0});
    yard_scene(root);
    PURR_CHECK(bakes_saying(root, PLAYER_SAYS_UP PLAYER_SAYS_POSES
                                  YARD_SAYS("Two", "stickUp", "Crate") YARD_SAYS("Two", "poses", "Crate")
                                  YARD_SAYS("Three", "glow", "StickUp")
                                  YARD_SAYS("Four", "glow", "Glow") YARD_SAYS("Four", "poses", "Glow")));
    free(root);
}

// The warning alone: every file the bake writes is the same, byte for byte, as with no field named, the match's own
// `rival` in the prefab and as an instance changes it among them
PURR_TEST(unity_what_a_view_hides_is_baked_as_before)
{
    char *root = scratch("same");
    char *assets = path_join(root, "Assets");
    static char said[8192];
    player_prefab(root, (sticks){0});
    yard_scene(root);
    unity_sources hiding = {0}, plain = {0};
    facts(root, HIDING);
    PURR_REQUIRE(bake_saying(assets, packages, 2, &hiding, said, sizeof said));
    PURR_CHECK(strstr(said, PLAYER_SAYS_UP) != NULL);
    facts(root, (game){"", "", "", "", false});
    PURR_REQUIRE(bake_saying(assets, packages, 2, &plain, said, sizeof said));
    PURR_CHECK(said[0] == '\0');
    PURR_CHECK(hiding.count == plain.count && strcmp(hiding.map, plain.map) == 0);
    PURR_CHECK(strstr(text_of(&hiding, "Assets/Player.prefab"), "rival = ") != NULL);
    for (int i = 0; i < hiding.count; i++) {
        const char *other = text_of(&plain, hiding.items[i].path);
        PURR_CHECK(other && strcmp(hiding.items[i].text, other) == 0);
    }
    unity_sources_free(&hiding);
    unity_sources_free(&plain);
    free(assets);
    free(root);
}
