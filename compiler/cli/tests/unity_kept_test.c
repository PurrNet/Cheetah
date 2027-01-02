// A bake kept beside the build (unity_kept_bake.inc): a project read again as the
// last build read it is taken from there, and one where anything the bake read is otherwise is read from the start. Each
// kind of thing a bake reads is changed here, and what comes is held to a bake with nothing kept.

#if !defined(_WIN32)
#define _DEFAULT_SOURCE // fileno, dup, and the times in struct stat under strict C
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "old_time.h"
#include "purr_test.h"
#include "say.h"
#include "sys.h"
#include "unity_assets.h"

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

#define ROOT PURR_UNITY_SCRATCH "_kept"
#define ASSETS ROOT "/project/Assets"
#define KEPT ROOT "/out"
#define CSHARP "project/" UNITY_CSHARP_FOLDER
#define PACKAGE ROOT "/box3d"

static void set_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

#define NAVMESH "aaf1000000000000000000000000f00d"
#define NAVMESH_EXPORT "project/Library/Purr/meshes/" NAVMESH "_23800000.navmesh"

static const unity_package packages[] = {{PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};

typedef struct copying {
    const char *from, *to;
} copying;

static void copy_entry(void *user, const char *name, bool is_dir);

static void copy_tree(const char *from, const char *to)
{
    sys_mkdirs(to);
    copying c = {from, to};
    sys_list(from, copy_entry, &c);
}

static void copy_entry(void *user, const char *name, const bool is_dir)
{
    const copying *c = user;
    char from[1024], to[1024];
    snprintf(from, sizeof from, "%s/%s", c->from, name);
    snprintf(to, sizeof to, "%s/%s", c->to, name);
    if (is_dir) copy_tree(from, to);
    else sys_copy_file(from, to);
}

static char *file_of(const char *name)
{
    static char path[1024];
    snprintf(path, sizeof path, ROOT "/%s", name);
    return path;
}

// `text` with its first `from` as `to`. To free.
static char *replaced(const char *text, const char *from, const char *to)
{
    const char *at = strstr(text, from);
    if (!at) return NULL;
    const size_t before = (size_t)(at - text), a = strlen(from), b = strlen(to), n = strlen(text);
    char *out = malloc(n - a + b + 1);
    if (!out) abort();
    memcpy(out, text, before);
    memcpy(out + before, to, b);
    memcpy(out + before + b, at + a, n - before - a + 1);
    return out;
}

// The two fixtures' projects in one: simulated classes and their facts, with Unity's physics, its settings and a mesh
// the editor exported. Its physics settings have Queries Hit Triggers off, which is said where the C# has a query.
static void kept_project(void)
{
    set_env("PURR_KEPT_CHECK", NULL); // which makes every bake again, and these count what is made again
    sys_remove_tree(ROOT);
    copy_tree(PURR_UNITY_OWN_PHYSICS_FIXTURE "/project", ROOT "/project");
    copy_tree(PURR_UNITY_IDENTITIES_FIXTURE "/project", ROOT "/project");
    sys_mkdirs(KEPT);
    sys_mkdirs(PACKAGE);
    sys_copy_file(PURR_BOX3D_PACKAGE "/unity.json", PACKAGE "/unity.json");
    char *settings = sys_read_file(file_of("project/ProjectSettings/DynamicsManager.asset"), NULL);
    PURR_REQUIRE(settings);
    char *off = replaced(settings, "m_QueriesHitTriggers: 1", "m_QueriesHitTriggers: 0");
    PURR_REQUIRE(off && sys_write_text(file_of("project/ProjectSettings/DynamicsManager.asset"), off));
    free(off);
    free(settings);
    // The scene's NavMesh, which the C# asks
    PURR_REQUIRE(sys_write_text(file_of(CSHARP "Walks.identities.json"),
        "{\"version\": 1, \"assembly\": \"Walks\", \"identities\": [],\n"
        " \"navigation\": [{\"said\": \"Navigation.FindPath\", \"agent\": \"\", \"file\": \"Assets/Walk.cs\", \"line\": 1}]}"));
    char *scene = sys_read_file(file_of("project/Assets/Level.unity"), NULL);
    PURR_REQUIRE(scene);
    char *walked = replaced(scene, "--- !u!", "--- !u!196 &4\nNavMeshSettings:\n  m_NavMeshData: {fileID: 23800000, guid: " NAVMESH ", type: 2}\n--- !u!");
    PURR_REQUIRE(walked && sys_write_text(file_of("project/Assets/Level.unity"), walked));
    free(walked);
    free(scene);
    sys_mkdirs(ROOT "/project/Library/Purr/meshes");
    PURR_REQUIRE(sys_write_text(file_of(NAVMESH_EXPORT),
        "{ \"purrnavmesh\": 1, \"agentTypeID\": 0, \"position\": [0,0,0], \"rotation\": [0,0,0,1],\n"
        "\"vertices\": [0,0,0,0,0,4,4,0,0],\n\"indices\": [0,1,2],\n\"areas\": [0] }\n"));
    PURR_REQUIRE(sys_write_text(file_of("project/ProjectSettings/NavMeshAreas.asset"),
        "%YAML 1.1\n--- !u!126 &1\nNavMeshProjectSettings:\n  areas:\n  - name: Walkable\n    cost: 1\n  - name: Mud\n    cost: 3\n"
        "  m_Settings:\n  - agentTypeID: 0\n    agentClimb: 0.75\n  m_SettingNames:\n  - Humanoid\n"));
    PURR_REQUIRE(sys_write_text(file_of("project/" UNITY_MATCH_PATH), "%YAML 1.1\n--- !u!114 &1\nMonoBehaviour:\n  maxPlayers: 8\n"));
    PURR_REQUIRE(sys_write_text(file_of("project/ProjectSettings/Physics2DSettings.asset"),
        "%YAML 1.1\n--- !u!19 &1\nPhysics2DSettings:\n  m_Gravity: {x: 0, y: -30}\n"));
    // An axis and a layer that the C# names
    PURR_REQUIRE(sys_write_text(file_of(CSHARP "Names.identities.json"),
        "{\"version\": 1, \"assembly\": \"Names\", \"identities\": [], \"layers\": [{\"layer\": \"Ghost\", \"name\": \"Ghost\"}],\n"
        " \"axes\": [{\"name\": \"Dash\", \"functions\": \"UnityEngine.Axes.Dash\", \"reads\": [\"down\"], \"file\": \"Assets/Car.cs\", \"line\": 1}],\n"
        " \"axis_keys\": [[\"q\", \"keyboard.q\"], [\"e\", \"keyboard.e\"]], \"axis_parts\": [], \"axis_defaults\": []}"));
    PURR_REQUIRE(sys_write_text(file_of("project/ProjectSettings/InputManager.asset"),
        "%YAML 1.1\n--- !u!13 &1\nInputManager:\n  m_Axes:\n  - m_Name: Dash\n    positiveButton: q\n    type: 0\n"));
    PURR_REQUIRE(sys_write_text(file_of("project/ProjectSettings/TagManager.asset"),
        "%YAML 1.1\n--- !u!78 &1\nTagManager:\n  layers:\n  - Default\n  - Ghost\n  - \n"));
    // An action of the Input System's that the C# reads, whose bindings are in a file only this asks for
    PURR_REQUIRE(sys_write_text(file_of(CSHARP "Aims.identities.json"),
        "{\"version\": 1, \"assembly\": \"Aims\", \"identities\": [],\n"
        " \"action_limits\": [{\"name\": \"Move\", \"actions\": [\"Move\"], \"fields\": [\"steer\"]}]}"));
    PURR_REQUIRE(sys_write_text(file_of("project/Assets/Controls.inputactions"),
        "{\"maps\": [{\"name\": \"Player\", \"actions\": [{\"name\": \"Move\", \"id\": \"m\"}],\n"
        " \"bindings\": [{\"path\": \"<Gamepad>/leftStick\", \"action\": \"Move\"}]}]}"));
}

// Reads the project, with what it says on stderr into `said`
static bool read_project(unity_sources *s, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(ASSETS, packages, 2, s);
    fflush(stderr);
    test_dup2(saved, test_fileno(stderr));
    test_close(saved);
    rewind(capture);
    said[fread(said, 1, capacity - 1, capture)] = '\0';
    fclose(capture);
    return read;
}

static bool same_text(const char *what, const char *a, const char *b)
{
    if ((!a && !b) || (a && b && strcmp(a, b) == 0)) return true;
    printf("    %s differs from a bake with nothing kept\n", what);
    return false;
}

// A bake with nothing kept: what every other bake of the same files has to be
typedef struct alone_bake {
    unity_sources s;
    char said[1 << 16];
    bool read;
    char *warned; // Its warnings, as a build that has nothing to do says them again
} alone_bake;

static void bake_alone(alone_bake *a)
{
    unity_assets_set_kept(NULL, NULL);
    const size_t start = say_so_far();
    a->read = read_project(&a->s, a->said, sizeof a->said);
    free(a->warned);
    a->warned = say_since(start);
    PURR_CHECK(a->s.indexed_metas > 0); // Only a bake opens a .meta
}

// Whether a bake is `alone`'s: every source, what it said and its warnings from `start` on
static bool same_bake(const char *what, const unity_sources *s, const char *said, const bool read, const size_t start,
                      const alone_bake *alone)
{
    const unity_sources *as = &alone->s;
    char *warned = say_since(start);
    bool same = read == alone->read && s->count == as->count && same_text("what it says", said, alone->said)
                && same_text("the warnings", warned, alone->warned)
                && same_text("the map", s->map, as->map) && same_text("the hints", s->objects, as->objects)
                && same_text("the meshes' list", s->meshes, as->meshes);
    for (int i = 0; same && i < s->count; i++) {
        same = same_text("a path", s->items[i].path, as->items[i].path) && same_text("a package", s->items[i].package, as->items[i].package)
               && same_text(s->items[i].path, s->items[i].text, as->items[i].text);
    }
    if (!same) printf("    %s: read %d and %d, sources %d and %d, warnings\n%s\nand\n%s\n%s\n", what, read, alone->read, s->count, as->count, warned, alone->warned, said);
    free(warned);
    return same;
}

// Reads the project as an editor's build does, and says whether it came from what was kept; and holds it to a bake
// with nothing kept, what each says and counts with it. `wrong`: the project can't be baked, and both say so
static bool taken_from_kept(const char *what, const alone_bake *alone, const bool wrong)
{
    static char said[1 << 16];
    unity_sources s;
    unity_assets_set_kept(KEPT, "purr one");
    const size_t start = say_so_far();
    const bool read = read_project(&s, said, sizeof said);
    unity_assets_set_kept(NULL, NULL);
    PURR_CHECK(same_bake(what, &s, said, read, start, alone));
    if (read == wrong) printf("    %s: read %d\n%s\n", what, read, said);
    PURR_CHECK(read == !wrong);
    const bool kept = s.indexed_metas == 0;
    unity_sources_free(&s);
    return kept;
}

typedef struct change {
    const char *name;
    const char *file; // From the scratch folder
    const char *from; // What of it is changed, NULL for the file made new
    const char *to;   // ...to this, NULL for the file removed
    const char *like; // The file it's made from, where it's made new and isn't `to`'s text alone
    bool stands;      // What's kept is still the project's: the bake reads none of it, or not as it changed
    bool wrong;       // The project can't be baked so: nothing is kept, and every build says why
} change;

static const change changes[] = {
    // What a save of C# does
    {"a C# class moved down its file", CSHARP "Assembly-CSharp.identities.json", "\"line\": 7", "\"line\": 1207", NULL, true, false},
    {"a method's body", CSHARP "Assembly-CSharp.purr", "\n", "\n// Another line\n", NULL, true, false},
    {"a script's file", "project/Assets/Scripts/Enemy.cs", "\n", "\n// Another line\n", NULL, true, false},
    {"a C# class's facts", CSHARP "Assembly-CSharp.identities.json", "\"transform\": true", "\"transform\": false", NULL, false, false},
    {"another assembly", CSHARP "Newer.identities.json", NULL, "{\"version\": 1, \"assembly\": \"Newer\", \"identities\": []}", NULL, false, false},
    {"C# that loads scenes", CSHARP "Assembly-CSharp.purr", "\n", "\n// UnityEngine.LoadSceneAt(next, 0)\n", NULL, false, false},
    {"C# that asks physics", CSHARP "Assembly-CSharp.purr", "\n", "\n// UnityQueryFilter(1)\n", NULL, false, false},
    {"C# that sets the match's settings", CSHARP "Newer.purr", NULL, "settings\n{\n    maxPlayers = 4;\n}\n", NULL, false, false},
    {"C# that sets none", CSHARP "Newer.purr", NULL, "component settings_of\n{\n}\n", NULL, true, false},
    // What the assets are
    {"a prefab", "project/Assets/Enemy.prefab", "m_IsActive: 1", "m_IsActive: 1 ", NULL, false, false},
    {"a scene", "project/Assets/Fixture/Yard.unity", "m_IsActive: 1", "m_IsActive: 1 ", NULL, false, false},
    {"a prefab's .meta", "project/Assets/Enemy.prefab.meta", "\n", "\n\n", NULL, false, false},
    {"an asset more", "project/Assets/Newer.prefab.meta", NULL, "fileFormatVersion: 2\nguid: 7e5700000000000000000000000000aa\n", NULL, false, false},
    {"an asset less", "project/Assets/Fixture/CrateNewer.prefab.meta", "", NULL, NULL, false, false},
    {"an asset less that a scene names", "project/Assets/Fixture/Dumbbell.prefab.meta", "", NULL, NULL, false, true},
    {"an input action's binding", "project/Assets/Controls.inputactions", "<Gamepad>/leftStick", "<Mouse>/delta", NULL, false, false},
    {"another file of input actions", "project/Assets/More.inputactions", NULL, "{\"maps\": []}", NULL, false, false},
    {"a physics material", "project/Assets/Fixture/Rubber.physicMaterial", "\n", "\n\n", NULL, false, false},
    {"a scene's unsaved copy", "project/" UNITY_UNSAVED_FOLDER "Assets/Fixture/Yard.unity", NULL, NULL, "project/Assets/Fixture/Yard.unity", false, false},
    // ...what the editor exported of them, and the project's settings
    {"a mesh's export", "project/Library/Purr/meshes/0000000000000000e000000000000000_10202.mesh", "", NULL, NULL, false, false},
    {"a NavMesh's export", NAVMESH_EXPORT, "0,0,4,", "0,0,5,", NULL, false, false},
    {"what the NavMesh's areas cost", "project/ProjectSettings/NavMeshAreas.asset", "cost: 3", "cost: 4", NULL, false, false},
    {"C# that no longer asks a NavMesh", CSHARP "Walks.identities.json", "\"navigation\"", "\"navigated\"", NULL, false, false},
    {"the physics settings", "project/ProjectSettings/DynamicsManager.asset", "y: -20,", "y: -2,", NULL, false, false},
    {"the match's settings", "project/" UNITY_MATCH_PATH, "maxPlayers: 8", "maxPlayers: 9", NULL, false, false},
    {"Physics 2D's settings", "project/ProjectSettings/Physics2DSettings.asset", "y: -30}", "y: -3}", NULL, false, false},
    {"the Input Manager's entries", "project/ProjectSettings/InputManager.asset", "positiveButton: q", "positiveButton: e", NULL, false, false},
    {"the layers", "project/ProjectSettings/TagManager.asset", "  - Ghost\n  - \n", "  - \n  - Ghost\n", NULL, false, false},
    {"a settings file's unsaved copy", "project/" UNITY_UNSAVED_FOLDER "ProjectSettings/DynamicsManager.asset", NULL, NULL,
     "project/ProjectSettings/DynamicsManager.asset", false, false},
    {"the build's scenes", "project/ProjectSettings/EditorBuildSettings.asset", NULL, "%YAML 1.1\n--- !u!1045 &1\nEditorBuildSettings:\n  m_Scenes: []\n", NULL, false, false},
    // ...and what purr has of the game and its packages
    {"the components' list", "project/" UNITY_COMPONENTS_FILE, "\n", "\n ", NULL, false, false},
    {"a package's rules", "box3d/unity.json", "\n", "\n ", NULL, false, false},
};

PURR_TEST(unity_kept_bake_stands_until_what_it_read_changes)
{
    static alone_bake original, changed;
    kept_project();
    bake_alone(&original);
    PURR_CHECK(!taken_from_kept("the first bake", &original, false));
    PURR_CHECK(taken_from_kept("nothing changed", &original, false));
    for (size_t i = 0; i < sizeof changes / sizeof changes[0]; i++) {
        const change *c = &changes[i];
        char *path = file_of(c->file);
        size_t size = 0;
        char *was = sys_read_file(path, &size);
        if (!c->from) { // Made new
            char folder[1024];
            snprintf(folder, sizeof folder, "%s", path);
            *strrchr(folder, '/') = '\0';
            sys_mkdirs(folder);
            char *like = c->like ? sys_read_file(file_of(c->like), NULL) : NULL;
            PURR_CHECK(!was);
            PURR_CHECK(sys_write_text(file_of(c->file), like ? like : c->to));
            free(like);
        } else if (!c->to) {
            PURR_CHECK(was && sys_remove(path));
        } else {
            char *now = was ? replaced(was, c->from, c->to) : NULL;
            PURR_CHECK(now && sys_write_text(path, now));
            free(now);
        }
        bake_alone(&changed);
        const bool kept = taken_from_kept(c->name, &changed, c->wrong);
        if (kept != c->stands) printf("    %s: %s\n", c->name, kept ? "the kept bake was taken" : "the project was read again");
        PURR_CHECK(kept == c->stands);
        PURR_CHECK(taken_from_kept(c->name, &changed, c->wrong) == !c->wrong); // ...and what was made then is kept
        unity_sources_free(&changed.s);
        path = file_of(c->file);
        if (was) PURR_CHECK(sys_write_file(path, was, size));
        else sys_remove(path);
        free(was);
        // The file put back is of a new time, so what it was read for is read again
        PURR_CHECK(taken_from_kept("as it was", &original, false) == c->stands);
    }
    unity_sources_free(&original.s);
    sys_remove_tree(ROOT);
}

static bool same_sources(const unity_sources *a, const unity_sources *b)
{
    bool same = a->count == b->count;
    for (int i = 0; same && i < a->count; i++) same = strcmp(a->items[i].text, b->items[i].text) == 0;
    return same;
}

// A change to the project's settings that the editor hasn't saved is in the build as it will be once it's saved
PURR_TEST(unity_unsaved_settings_read_from_the_editor_copy)
{
    static const struct {
        const char *file, *from, *to;
    } settings[] = {
        {"DynamicsManager.asset", "y: -20,", "y: -2,"}, {"Physics2DSettings.asset", "y: -30}", "y: -3}"},
        {"TagManager.asset", "  - Ghost\n  - \n", "  - \n  - Ghost\n"}, {"InputManager.asset", "positiveButton: q", "positiveButton: e"},
        {"NavMeshAreas.asset", "cost: 3", "cost: 4"}, {"EditorBuildSettings.asset", "enabled: 1", "enabled: 0"},
    };
    static alone_bake before, unsaved;
    kept_project();
    PURR_REQUIRE(sys_write_text(file_of("project/ProjectSettings/EditorBuildSettings.asset"),
        "%YAML 1.1\n--- !u!1045 &1\nEditorBuildSettings:\n  m_Scenes:\n  - enabled: 1\n    path: Assets/Level.unity\n"
        "    guid: a0000000000000000000000000000003\n"));
    PURR_REQUIRE(sys_mkdirs(file_of("project/" UNITY_UNSAVED_FOLDER "ProjectSettings")));
    bake_alone(&before);
    for (size_t i = 0; i < sizeof settings / sizeof settings[0]; i++) {
        char file[256], copy[256];
        snprintf(file, sizeof file, "project/ProjectSettings/%s", settings[i].file);
        snprintf(copy, sizeof copy, "project/" UNITY_UNSAVED_FOLDER "ProjectSettings/%s", settings[i].file);
        char *was = sys_read_file(file_of(file), NULL), *now = was ? replaced(was, settings[i].from, settings[i].to) : NULL;
        PURR_REQUIRE(now);
        const unsigned long long stamp = unity_assets_stamp(ASSETS);
        PURR_CHECK(sys_write_text(file_of(copy), now));
        PURR_CHECK(unity_assets_stamp(ASSETS) != stamp);
        bake_alone(&unsaved);
        if (same_sources(&unsaved.s, &before.s)) printf("    %s: the change isn't in the build\n", settings[i].file);
        PURR_CHECK(!same_sources(&unsaved.s, &before.s));
        PURR_CHECK(sys_remove(file_of(copy)) && sys_write_text(file_of(file), now)); // Saved: the editor's copy goes
        PURR_CHECK(unity_assets_stamp(ASSETS) != stamp);
        PURR_CHECK(!taken_from_kept(settings[i].file, &unsaved, false));
        unity_sources_free(&before.s);
        before.s = unsaved.s;
        free(was);
        free(now);
    }
    unity_sources_free(&before.s);
    sys_remove_tree(ROOT);
}

// A prefab and a scene of other bytes but the same size and time are read again, whether the one walk of Assets says so
// or the file itself does
PURR_TEST(unity_kept_bake_sees_a_file_changed_with_its_old_time)
{
    static const char *const files[] = {"project/Assets/Enemy.prefab", "project/Assets/Fixture/Yard.unity",
                                        "project/ProjectSettings/DynamicsManager.asset"};
    static const char *const from[] = {"m_IsActive: 1", "m_IsActive: 1", "y: -20,"};
    static const char *const to[] = {"m_IsActive: 0", "m_IsActive: 0", "y: -10,"};
    static alone_bake original, changed;
    for (int walk = 0; walk < 2; walk++) {
        kept_project();
        bake_alone(&original);
        PURR_CHECK(!taken_from_kept("the first bake", &original, false));
        PURR_CHECK(taken_from_kept("nothing changed", &original, false));
        for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
            char *was = sys_read_file(file_of(files[i]), NULL);
            char *now = was ? replaced(was, from[i], to[i]) : NULL;
            PURR_REQUIRE(now && strlen(now) == strlen(was));
            PURR_REQUIRE(written_with_old_time(file_of(files[i]), now, strlen(now)));
            free(was);
            free(now);
            bake_alone(&changed);
            if (walk) unity_assets_walk_begin(ASSETS);
            const bool kept = taken_from_kept(files[i], &changed, false);
            if (walk) unity_assets_walk_end();
            if (kept) printf("    %s: the kept bake was taken\n", files[i]);
            PURR_CHECK(!kept);
            PURR_CHECK(taken_from_kept(files[i], &changed, false)); // The walk and the file say the same of it
            unity_sources_free(&changed.s);
        }
        unity_sources_free(&original.s);
    }
    sys_remove_tree(ROOT);
}

// Another purr, another kind of build and a file cut short are none of what's kept
PURR_TEST(unity_kept_bake_is_one_purrs)
{
    kept_project();
    static char said[1 << 16];
    unity_sources s;
    unity_assets_set_kept(KEPT, "purr one");
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas > 0);
    unity_sources_free(&s);
    unity_assets_set_kept(KEPT, "purr two");
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas > 0);
    unity_sources_free(&s);
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas == 0);
    unity_sources_free(&s);
    unity_assets_set_dev(false);
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas > 0);
    unity_sources_free(&s);
    unity_assets_set_dev(true);
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas == 0); // Each kind its own
    unity_sources_free(&s);
    // The last bytes gone
    const char *file = KEPT "/bake10000.kept";
    size_t size = 0;
    char *body = sys_read_file(file, &size);
    PURR_REQUIRE(body && size > 100);
    PURR_CHECK(sys_write_file(file, body, size - 100));
    free(body);
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas > 0);
    unity_sources_free(&s);
    PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas == 0);
    unity_sources_free(&s);
    unity_assets_set_kept(NULL, NULL);
    sys_remove_tree(ROOT);
}

static bool asks_for(const char *package)
{
    const char *names[16];
    unity_assets_set_kept(KEPT, "purr one");
    const int count = unity_physics_packages(ASSETS, names);
    unity_assets_set_kept(NULL, NULL);
    const char *alone[16];
    const int alone_count = unity_physics_packages(ASSETS, alone);
    bool found = false, same = count == alone_count;
    for (int i = 0; i < count; i++) {
        found |= strcmp(names[i], package) == 0;
        same = same && strcmp(names[i], alone[i]) == 0;
    }
    PURR_CHECK(same);
    return found;
}

// The packages a project's assets need, kept the same way, come and go with what asks for them
PURR_TEST(unity_kept_packages_follow_the_assets)
{
    kept_project();
    PURR_CHECK(asks_for("box3d"));
    PURR_CHECK(!asks_for("animator"));
    PURR_CHECK(!asks_for("animator"));
    PURR_CHECK(sys_exists(KEPT "/packages.kept"));
    char *scene = sys_read_file(ASSETS "/Level.unity", NULL);
    PURR_REQUIRE(scene);
    const size_t size = strlen(scene) + 256;
    char *animated = malloc(size);
    PURR_REQUIRE(animated);
    snprintf(animated, size, "%s--- !u!114 &990001\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " PURR_ANIMATOR_GUID ", type: 3}\n", scene);
    PURR_CHECK(sys_write_text(ASSETS "/Level.unity", animated));
    PURR_CHECK(asks_for("animator"));
    PURR_CHECK(asks_for("animator"));
    PURR_CHECK(sys_write_text(ASSETS "/Level.unity", scene));
    PURR_CHECK(!asks_for("animator"));
    free(animated);
    free(scene);
    // ...in a scene the editor hasn't saved too
    sys_mkdirs(ROOT "/project/" UNITY_UNSAVED_FOLDER "Assets");
    PURR_CHECK(sys_write_text(ROOT "/project/" UNITY_UNSAVED_FOLDER "Assets/Level.unity",
                              "%YAML 1.1\n--- !u!114 &990001\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " PURR_ANIMATOR_GUID ", type: 3}\n"));
    PURR_CHECK(asks_for("animator"));
    sys_remove_tree(ROOT);
}

// Prefabs and scenes read by threads ahead of the bake (unity_ahead.inc) are the bake one thread makes, whichever of
// them reads a file first: a scene's prefabs before their own turn, an unsaved scene, a prefab that's wrong
PURR_TEST(unity_bake_read_ahead_is_one_threads)
{
    enum { MANY = 30 };
    static alone_bake one;
    static char said[1 << 16];
    const char *limit = sys_env("PURR_JOBS");
    char jobs[32] = "";
    if (limit) snprintf(jobs, sizeof jobs, "%s", limit);
    kept_project();
    char *prefab = sys_read_file(ASSETS "/Enemy.prefab", NULL), *scene = sys_read_file(ASSETS "/Fixture/Yard.unity", NULL);
    PURR_REQUIRE(prefab && scene);
    sys_mkdirs(ASSETS "/Many");
    for (int i = 0; i < MANY; i++) {
        char name[128], meta[128];
        snprintf(name, sizeof name, i % 3 ? "Many/Copy%d.prefab" : "Many/Placed%d.unity", i);
        // Every third is a scene with the prefab's objects and an instance of the copy after it, or of the first of all:
        // read before that one's turn, or after it
        const size_t capacity = strlen(prefab) + 512;
        char *instance = malloc(capacity);
        PURR_REQUIRE(instance);
        snprintf(instance, capacity, "%s--- !u!1001 &100100000\nPrefabInstance:\n  m_Modification:\n    m_Modifications: []\n"
                 "  m_SourcePrefab: {fileID: 100100000, guid: 7e57%028d, type: 3}\n", prefab, i % 2 ? 1 : i + 1);
        char path[256];
        snprintf(path, sizeof path, ASSETS "/%s", name);
        PURR_CHECK(sys_write_text(path, i % 3 ? prefab : instance));
        free(instance);
        snprintf(path, sizeof path, ASSETS "/%s.meta", name);
        snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: 7e57%028d\n", i);
        PURR_CHECK(sys_write_text(path, meta));
    }
    sys_mkdirs(ROOT "/project/" UNITY_UNSAVED_FOLDER "Assets/Fixture");
    char *unsaved = replaced(scene, "m_IsActive: 1", "m_IsActive: 0");
    PURR_CHECK(unsaved && sys_write_text(ROOT "/project/" UNITY_UNSAVED_FOLDER "Assets/Fixture/Yard.unity", unsaved));
    free(unsaved);
    free(scene);
    for (int wrong = 0; wrong < 2; wrong++) {
        // An instance of a prefab that isn't in the project
        if (wrong) PURR_CHECK(sys_remove(ASSETS "/Many/Copy1.prefab.meta"));
        set_env("PURR_JOBS", "1");
        bake_alone(&one);
        if (one.read == wrong || (!wrong && one.s.count <= MANY)) printf("    read %d, %d sources\n%s\n", one.read, one.s.count, one.said);
        PURR_CHECK(one.read == !wrong && (wrong || one.s.count > MANY));
        for (int round = 0; round < 6; round++) {
            set_env("PURR_JOBS", round % 2 ? "2" : "8");
            unity_sources s;
            const size_t start = say_so_far();
            const bool read = read_project(&s, said, sizeof said);
            PURR_CHECK(same_bake("read ahead", &s, said, read, start, &one));
            unity_sources_free(&s);
        }
        unity_sources_free(&one.s);
    }
    set_env("PURR_JOBS", jobs[0] ? jobs : NULL);
    free(prefab);
    sys_remove_tree(ROOT);
}

// The build of the declarations alone, after one that failed, takes the bake that one made, whichever kind it was
PURR_TEST(unity_kept_bake_is_lent_to_another_build)
{
    static char said[1 << 16];
    static alone_bake alone;
    kept_project();
    sys_mkdirs(KEPT "/declared");
    bake_alone(&alone);
    for (int batch = 0; batch < 2; batch++) {
        unity_sources s;
        unity_assets_set_listeners(false, batch, batch);
        unity_assets_set_kept(KEPT, "purr one");
        PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas > 0);
        unity_sources_free(&s);
        unity_assets_set_listeners(false, false, false);
        unity_assets_set_kept(KEPT "/declared", "purr one");
        unity_assets_set_lender(KEPT);
        const size_t start = say_so_far();
        const bool read = read_project(&s, said, sizeof said);
        PURR_CHECK(s.indexed_metas == 0); // No bake opened a .meta
        PURR_CHECK(same_bake("lent", &s, said, read, start, &alone));
        unity_sources_free(&s);
        // Another purr's isn't taken
        unity_assets_set_kept(KEPT "/declared", "purr two");
        PURR_CHECK(read_project(&s, said, sizeof said) && s.indexed_metas > 0);
        unity_sources_free(&s);
        sys_remove_tree(KEPT);
        sys_mkdirs(KEPT "/declared");
    }
    unity_assets_set_lender(NULL);
    unity_assets_set_kept(NULL, NULL);
    unity_sources_free(&alone.s);
    sys_remove_tree(ROOT);
}

#define COPIES 4

// Writes each scene and prefab under `folder` again with COPIES more of every prefab instance in it, the second with
// another number in its first change
static void many_instances(void *user, const char *name, const bool is_dir)
{
    const char *folder = user;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    if (is_dir) {
        sys_list(path, many_instances, path);
        return;
    }
    const char *dot = strrchr(name, '.');
    if (!dot || (strcmp(dot, ".unity") != 0 && strcmp(dot, ".prefab") != 0)) return;
    char *text = sys_read_file(path, NULL);
    PURR_REQUIRE(text);
    static const char head[] = "--- !u!1001 &";
    size_t added = 0, room = strlen(text) + 1;
    for (const char *at = text; (at = strstr(at, head)) != NULL; at++) {
        const char *end = strstr(at + 1, "\n--- ");
        room += (size_t)COPIES * ((end ? (size_t)(end - at) : strlen(at)) + 64);
    }
    char *more = malloc(room);
    PURR_REQUIRE(more);
    for (const char *at = text; (at = strstr(at, head)) != NULL; at++) {
        const char *line = strchr(at, '\n'), *end = strstr(at + 1, "\n--- ");
        if (!line || strstr(at, " stripped") == line - strlen(" stripped")) continue;
        const long long id = strtoll(at + sizeof head - 1, NULL, 10);
        for (int i = 1; i <= COPIES; i++) {
            const size_t n = end ? (size_t)(end - line) : strlen(line);
            char *body = malloc(n + 1);
            PURR_REQUIRE(body);
            memcpy(body, line, n);
            body[n] = '\0';
            char *changed = i == 2 ? replaced(body, "value: 0", "value: 3") : NULL;
            added += (size_t)snprintf(more + added, room - added, "%s%lld%s\n", head, id / 7 + i * 1000003ll, changed ? changed : body);
            free(changed);
            free(body);
        }
    }
    if (added) {
        FILE *out = fopen(path, "ab");
        PURR_REQUIRE(out);
        if (text[strlen(text) - 1] != '\n') fputc('\n', out);
        fwrite(more, 1, added, out);
        fclose(out);
    }
    free(more);
    free(text);
}

// A prefab instanced many times is expanded twice and copied for the rest (unity_sources.inc): what is baked and said
// is what expanding it for each instance gives, which is what PURR_KEPT_CHECK does. Right and wrong projects, with
// prefabs in prefabs, references between their objects, and instances that change, remove and add to them.
PURR_TEST(unity_bake_copies_of_a_prefab_are_as_it_expanded)
{
    static const char *const projects[] = {PURR_UNITY_FIXTURE, PURR_UNITY_COMPONENTS_FIXTURE, PURR_UNITY_OWN_PHYSICS_FIXTURE "/project/Assets",
                                           PURR_UNITY_IDENTITIES_FIXTURE "/project/Assets", PURR_UNITY_IDENTITIES_FIXTURE "/faults/Assets",
                                           PURR_UNITY_IDENTITIES_FIXTURE "/prefabs/Assets"};
    static char said[1 << 16];
    static alone_bake apart;
    const size_t count = sizeof projects / sizeof projects[0];
    for (size_t k = 0; k <= count; k++) {
        const size_t i = k % count;
        kept_project(); // Its C#'s facts and settings
        sys_remove_tree(ASSETS);
        copy_tree(projects[i], ASSETS);
        char from[1024];
        snprintf(from, sizeof from, "%.*sLibrary", (int)(strlen(projects[i]) - strlen("Assets")), projects[i]);
        if (sys_is_dir(from)) copy_tree(from, ROOT "/project/Library");
        // ...and once with a prefab gone that another prefab has, which is said for each instance of that one
        if (k == count) PURR_CHECK(sys_remove(ASSETS "/Fixture/Thing.prefab.meta"));
        char assets[] = ASSETS;
        sys_list(ASSETS, many_instances, assets);
        set_env("PURR_KEPT_CHECK", "1");
        bake_alone(&apart);
        set_env("PURR_KEPT_CHECK", NULL);
        PURR_CHECK(k == count ? !apart.read : apart.s.count > 0);
        unity_sources s;
        const size_t start = say_so_far();
        const bool read = read_project(&s, said, sizeof said);
        PURR_CHECK(same_bake(projects[i], &s, said, read, start, &apart));
        unity_sources_free(&s);
        unity_sources_free(&apart.s);
    }
    sys_remove_tree(ROOT);
}
