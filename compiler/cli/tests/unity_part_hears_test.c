// A script on a child collider's object, baked (unity_physics.inc, physics_part_hears):
// a part whose object has a simulated class that hears touches (the facts' `touches`) is
// marked the package's PartHears, `above` on a second collider of a kind, and the game's glue has the package's
// "partsSource", which sends such a part its body's touches; a 3D class that has Unity's OnCollisionEnter or
// OnCollisionExit there (the facts' `collisions`) is told they never run, as Unity's PhysX sends a collision to the
// Rigidbody's object alone. A game with no such part bakes byte for byte as it would with no "partsSource" at all.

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
    char *root = path_join(PURR_UNITY_PART_HEARS_SCRATCH, name);
    sys_remove_tree(root);
    sys_mkdirs(root);
    return root;
}

// The game's facts: Feet and Hitbox, simulated classes whose scripts are Assets/Scripts/<name>.cs, each with what its
// facts say it hears (`"touches": [...], ` and the like, or "")
static void facts(const char *root, const char *feet, const char *hitbox)
{
    char text[2048];
    snprintf(text, sizeof text,
             "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
             "{\"name\": \"Feet\", \"class\": \"Feet\", \"file\": \"Assets/Scripts/Feet.cs\", \"line\": 4, \"fields\": [], "
             "\"requires\": [], %s\"methods\": [], \"commands\": []}, "
             "{\"name\": \"Hitbox\", \"class\": \"Hitbox\", \"file\": \"Assets/Scripts/Hitbox.cs\", \"line\": 4, "
             "\"fields\": [], \"requires\": [], %s\"methods\": [], \"commands\": []}], \"shapes\": [], \"enums\": []}\n",
             feet, hitbox);
    put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, text);
    put(root, "Assets/Scripts/Feet.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000fee7\n");
    put(root, "Assets/Scripts/Hitbox.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000b0c5\n");
}

// A Transform's document: `at` its place, under `father` (0 for none), `children` its children's lines
static void transform(char *out, const size_t size, const int id, const int object, const char *at, const int father,
                      const char *children)
{
    snprintf(out, size,
             "--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
             "  m_LocalPosition: %s\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:%s\n  m_Father: {fileID: %d}\n",
             id, object, at, children, father);
}

// A walker: a Rigidbody (2D's where `two`) with a box of its own, and under it Feet, a solid box and a smaller one, and
// Hitbox, a trigger box and a smaller one. The classes Feet and Hitbox are on those objects, or on the walker's own
// where `on_body`
static void walker_prefab(const char *root, const bool two, const bool on_body)
{
    char walker[1024], feet[1024], hitbox[1024], text[8192];
    transform(walker, sizeof walker, 101, 100, "{x: 0, y: 0, z: 0}", 0, "\n  - {fileID: 201}\n  - {fileID: 301}");
    transform(feet, sizeof feet, 201, 200, "{x: 0, y: -0.5, z: 0}", 101, " []");
    transform(hitbox, sizeof hitbox, 301, 300, "{x: 1, y: 0, z: 0}", 101, " []");
#define BOX(id, object, trigger, size)                                                                                 \
    (two ? "--- !u!61 &" #id "\nBoxCollider2D:\n  m_GameObject: {fileID: " #object "}\n  m_Enabled: 1\n  m_Density: 1\n" \
           "  m_IsTrigger: " #trigger "\n  m_UsedByEffector: 0\n  m_Offset: {x: 0, y: 0}\n  m_Size: {x: " size ", y: " size "}\n" \
         : "--- !u!65 &" #id "\nBoxCollider:\n  m_GameObject: {fileID: " #object "}\n  m_IsTrigger: " #trigger "\n"     \
           "  m_Enabled: 1\n  m_Size: {x: " size ", y: " size ", z: " size "}\n  m_Center: {x: 0, y: 0, z: 0}\n")
#define SCRIPT(id, guid)                                                                                               \
    "--- !u!114 &" #id "\nMonoBehaviour:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n"                              \
    "  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n"
    const char *mine = "  - component: {fileID: 202}\n  - component: {fileID: 302}\n";
    snprintf(text, sizeof text,
             "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
             "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 103}\n"
             "  - component: {fileID: 104}\n%s  m_Name: Walker\n  m_IsActive: 1\n%s%s%s"
             "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n%s"
             "  - component: {fileID: 204}\n  - component: {fileID: 205}\n  m_Name: Feet\n  m_IsActive: 1\n%s"
             SCRIPT(202, "7e57000000000000000000000000fee7") "%s%s"
             "--- !u!1 &300\nGameObject:\n  m_Component:\n  - component: {fileID: 301}\n%s"
             "  - component: {fileID: 304}\n  - component: {fileID: 305}\n  m_Name: Hitbox\n  m_IsActive: 1\n%s"
             SCRIPT(302, "7e57000000000000000000000000b0c5") "%s%s",
             on_body ? mine : "", walker,
             two ? "--- !u!114 &103\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: 100}\n  m_BodyType: 0\n  m_Simulated: 1\n  m_Mass: 1\n"
                 : "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  m_Mass: 1\n",
             BOX(104, 100, 0, "1"), on_body ? "" : "  - component: {fileID: 202}\n", feet, on_body ? 100 : 200,
             BOX(204, 200, 0, "0.4"), BOX(205, 200, 0, "0.2"), on_body ? "" : "  - component: {fileID: 302}\n", hitbox,
             on_body ? 100 : 300, BOX(304, 300, 1, "1"), BOX(305, 300, 1, "0.5"));
#undef BOX
#undef SCRIPT
    put(root, "Assets/Walker.prefab", text);
    put(root, "Assets/Walker.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000001\n");
}

static void sources_free(unity_sources *s)
{
    unity_sources_free(s);
    *s = (unity_sources){0};
}

// A file's text past a glue's first line, which names the unity.json it is from (the package's folder, which is the
// test's own for the package with no "partsSource")
static const char *past_from(const char *text)
{
    const char *end = strchr(text, '\n');
    if (strncmp(text, "// From ", 8) != 0 || !end) return text;
    const char *json = strstr(text, "/unity.json: ");
    return json && json < end ? end + 1 : text;
}

// Whether two bakes wrote the same files, byte for byte but for the line that names where a glue is from, saying the
// first that differs
static bool same_bakes(const unity_sources *a, const unity_sources *b)
{
    bool same = a->count == b->count;
    for (int i = 0; same && i < a->count; i++) {
        const char *other = text_of(b, a->items[i].path);
        if (other && strcmp(past_from(a->items[i].text), past_from(other)) == 0) continue;
        printf("    %s differs:\n%s\n    from:\n%s\n", a->items[i].path, a->items[i].text, other ? other : "(missing)");
        same = false;
    }
    if (a->count != b->count) printf("    %d files, and %d\n", a->count, b->count);
    return same;
}

// The package `name`'s unity.json in a folder of the test's own, with no "partsSource": the package as it was before
// a part was heard, which the bake reads (unity_mapping.c)
static char *package_without_parts(const char *root, const char *from, const char *name)
{
    char *source = path_join(from, "unity.json");
    char *text = sys_read_file(source, NULL);
    free(source);
    if (!text) return NULL;
    char *at = strstr(text, ",\n  \"partsSourceAbout\"");
    if (at) strcpy(at, "\n}\n");
    char *folder = path_join(root, name);
    put(folder, "unity.json", text);
    free(text);
    return folder;
}

// Hitbox, a trigger's object under a Rigidbody, is marked where its class hears its touches (its second box `above`,
// its touches its object's), and the glue has the package's "partsSource"; its OnCollisionEnter is said never to run
// there. Feet, a solid box's object, is not marked, as Unity's PhysX tells it of no touch, and its OnCollisionEnter,
// OnCollisionExit and trigger messages are said never to run, with where to hear them, once each
PURR_TEST(unity_part_hears_3d)
{
    char *root = scratch("three");
    facts(root, "\"touches\": [\"Box3D.Touched\"], \"collisions\": [\"OnCollisionEnter\", \"OnCollisionExit\"], ",
          "\"touches\": [\"Box3D.Parted\", \"Box3D.Touched\"], \"collisions\": [\"OnCollisionEnter\"], ");
    walker_prefab(root, false, false);
    char *assets = path_join(root, "Assets");
    static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    unity_sources s = {0};
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *walker = text_of(&s, "Assets/Walker.prefab");
    PURR_CHECK(has(walker, "    entity Feet // Feet\n"));
    PURR_CHECK(has(walker, "        Feet;\n        Box3D.Part;\n        Box3D.Box {"));
    PURR_CHECK(has(walker, "    entity Hitbox // Hitbox\n"));
    PURR_CHECK(has(walker, "        Box3D.Part;\n        Box3D.PartHears;\n        Box3D.Box { offset = float3(1, 0, 0), density = 0, sensor = true };\n"));
    // One mark `above`: on Hitbox's second box, the entity after Feet's
    const char *mark = "            Box3D.Part;\n            Box3D.PartHears { above = true };\n";
    const char *above = strstr(walker ? walker : "", mark);
    PURR_CHECK(above && above > strstr(walker, "    entity Hitbox // Hitbox\n") && !strstr(above + strlen(mark), "PartHears"));
    const char *glue = text_of(&s, "Library/Purr/Unity.Box3D.purr");
    PURR_CHECK(has(glue, "    component PartHears\n"));
    PURR_CHECK(lacks(glue, "PartSwitches"));
    PURR_CHECK(has(glue, "        if (!touched.sensor || touched.part == this || !world.TryGet<PartHears>(touched.part, out var hears)) return;\n"));
    PURR_CHECK(has(said, "Assets/Walker.prefab: warning: "));
    PURR_CHECK(has(said, " has Feet, whose OnCollisionEnter and OnCollisionExit never run on a solid collider's "
                         "object under a PurrRigidbody, because only scripts on the body's object, Walker, get "
                         "collisions, as in Unity. Move it to a script on Walker and read "
                         "`collision.GetContact(0).thisCollider`, or make this collider a trigger and use "
                         "OnTriggerEnter and OnTriggerExit here\n"));
    PURR_CHECK(has(said, " has Hitbox, whose OnCollisionEnter never runs on a collider's object under a "
                         "PurrRigidbody, because only scripts on the body's object, Walker, get collisions, as in "
                         "Unity. Move it to a script on Walker and read `collision.GetContact(0).thisCollider`. "
                         "OnTriggerEnter and OnTriggerExit do run here\n"));
    sources_free(&s);
    free(assets);
    free(root);
}

// A solid part's class that hears a trigger's touch and has no collision message: not marked, and its handlers of a
// touch said never to run there
PURR_TEST(unity_part_hears_3d_solid_trigger_handlers)
{
    char *root = scratch("solid");
    facts(root, "\"touches\": [\"Box3D.Parted\", \"Box3D.Touched\"], ", "");
    walker_prefab(root, false, false);
    char *assets = path_join(root, "Assets");
    static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    unity_sources s = {0};
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    PURR_CHECK(lacks(text_of(&s, "Assets/Walker.prefab"), "PartHears"));
    PURR_CHECK(has(said, " has Feet, whose handlers of a touch never run on a solid collider's object under a "
                         "PurrRigidbody, because only scripts on the body's object, Walker, get collisions, as in "
                         "Unity. Move it to a script on Walker and read `collision.GetContact(0).thisCollider`, or "
                         "make this collider a trigger and use OnTriggerEnter and OnTriggerExit here"));
    PURR_CHECK(lacks(said, "has Hitbox"));
    sources_free(&s);
    free(assets);
    free(root);
}

// Where the class of a part's object may make its collider a trigger, or solid (the facts' `switchesColliders`): its parts
// are marked PartSwitches, solid ones too, which hear a trigger's touch only while they are one, and the glue has the
// package's "partsSwitchedSource"; nothing is said of its handlers. The Hitbox, whose code changes none, is as it was
PURR_TEST(unity_part_hears_3d_switched)
{
    char *root = scratch("switched");
    facts(root, "\"touches\": [\"Box3D.Parted\", \"Box3D.Touched\"], \"switchesColliders\": true, ",
          "\"touches\": [\"Box3D.Touched\"], ");
    walker_prefab(root, false, false);
    char *assets = path_join(root, "Assets");
    static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    unity_sources s = {0};
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box3d, 1, &s, said, sizeof said));
    const char *walker = text_of(&s, "Assets/Walker.prefab");
    PURR_CHECK(has(walker, "        Feet;\n        Box3D.Part;\n        Box3D.PartSwitches;\n"));
    PURR_CHECK(has(walker, "            Box3D.PartSwitches { above = true };\n"));
    PURR_CHECK(has(walker, "        Box3D.PartHears;\n"));
    const char *glue = text_of(&s, "Library/Purr/Unity.Box3D.purr");
    PURR_CHECK(has(glue, "    component PartHears\n"));
    PURR_CHECK(has(glue, "    component PartSwitches\n"));
    PURR_CHECK(lacks(said, "never run"));
    sources_free(&s);
    free(assets);
    free(root);
}

// The same in 2D, where a collision is the child's object's too: both marked, the glue has Box2D's "partsSource", and
// nothing is said
PURR_TEST(unity_part_hears_2d)
{
    char *root = scratch("two");
    facts(root, "\"touches\": [\"Box2D.Parted\", \"Box2D.Touched\"], ", "\"touches\": [\"Box2D.Touched\"], ");
    walker_prefab(root, true, false);
    char *assets = path_join(root, "Assets");
    static const unity_package box2d[] = {{PURR_BOX2D_PACKAGE, "Box2D"}};
    unity_sources s = {0};
    static char said[8192];
    PURR_REQUIRE(bake_saying(assets, box2d, 1, &s, said, sizeof said));
    const char *walker = text_of(&s, "Assets/Walker.prefab");
    PURR_CHECK(has(walker, "        Box2D.Part;\n        Box2D.PartHears;\n"));
    PURR_CHECK(has(walker, "            Box2D.Part;\n            Box2D.PartHears { above = true };\n"));
    const char *glue = text_of(&s, "Library/Purr/Unity.Box2D.purr");
    PURR_CHECK(has(glue, "    component PartHears\n"));
    PURR_CHECK(has(glue, "    event(Hit hit) HitPart(with Body, World world)\n"));
    PURR_CHECK(lacks(said, "warning"));
    sources_free(&s);
    free(assets);
    free(root);
}

// A game with no script that hears touches on a child collider's object pays nothing: whether its classes hear no
// touches, or hear them on the Rigidbody's object alone, every file it bakes, its glue among them, is byte for byte what
// the bake writes with a Box3D whose unity.json has no "partsSource" at all. So its C is too: purrc makes it of these
// files alone
PURR_TEST(unity_part_hears_nothing_where_none_hears)
{
    char *root = scratch("none");
    char *assets = path_join(root, "Assets");
    char *before = package_without_parts(root, PURR_BOX3D_PACKAGE, "box3d_before");
    PURR_REQUIRE(before != NULL);
    const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    const unity_package without[] = {{before, "Box3D"}};
    static char said[8192];
    for (int on_body = 0; on_body < 2; on_body++) {
        // On their parts' objects, Feet and Hitbox hear nothing of the physics; on the walker's, they hear its touches
        if (on_body) facts(root, "\"touches\": [\"Box3D.Touched\"], ", "\"touches\": [\"Box3D.Parted\", \"Box3D.Touched\"], ");
        else facts(root, "", "");
        walker_prefab(root, false, on_body);
        unity_sources now = {0}, was = {0};
        PURR_REQUIRE(bake_saying(assets, box3d, 1, &now, said, sizeof said));
        PURR_CHECK(has(text_of(&now, "Assets/Walker.prefab"), on_body ? "    Feet;\n" : "        Feet;\n"));
        PURR_CHECK(lacks(text_of(&now, "Assets/Walker.prefab"), "PartHears"));
        PURR_CHECK(lacks(text_of(&now, "Library/Purr/Unity.Box3D.purr"), "PartHears"));
        PURR_CHECK(lacks(said, "warning"));
        PURR_REQUIRE(bake_saying(assets, without, 1, &was, said, sizeof said));
        PURR_CHECK(same_bakes(&now, &was));
        sources_free(&now);
        sources_free(&was);
    }
    free(before);
    free(assets);
    free(root);
}
