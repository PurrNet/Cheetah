// The game's C# for Unity (unity_code.h). unity/Sample/Library/Purr/package holds one game's schema (schema.json,
// kept by hand: the game it was built from, Bounce.purr, isn't in this repository, so no build here writes it again),
// and that folder and unity/Sample/Packages/dev.purrnet.cheetah.generated every file purr writes of that schema and of
// the outline of the game's declarations (tests/unity_sample/outline.json, cut to Bounce.purr's types). This purr writes each of those files again, and no
// other; and a component's script GUID is its name's.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"
#include "unity_code.h"

// Whether two files hold one text, whichever line endings a checkout gave them.
static bool same_text(const char *a_path, const char *b_path)
{
    size_t a_size = 0, b_size = 0;
    char *a = sys_read_file(a_path, &a_size), *b = sys_read_file(b_path, &b_size);
    bool same = a && b;
    size_t i = 0, k = 0;
    while (same && (i < a_size || k < b_size)) {
        if (i < a_size && a[i] == '\r') i++;
        else if (k < b_size && b[k] == '\r') k++;
        else if (i < a_size && k < b_size && a[i] == b[k]) i++, k++;
        else same = false;
    }
    if (!same) printf("    %s differs from %s\n", a_path, b_path);
    free(a);
    free(b);
    return same;
}

// One folder of the sample's against the same folder of what this purr wrote: each file there but the schema is one
// purr writes, with the same text, and purr writes no file that isn't there.
typedef struct package_folder {
    const char *kept, *written;
    bool written_side; // Listing what was written, for a file the package hasn't
    int count;         // The package's files compared
    bool same;
} package_folder;

static void package_file(void *user, const char *name, const bool is_dir)
{
    package_folder *f = user;
    if (is_dir) return;
    char kept[1024], written[1024];
    snprintf(kept, sizeof kept, "%s/%s", f->kept, name);
    snprintf(written, sizeof written, "%s/%s", f->written, name);
    if (f->written_side) {
        if (!sys_exists(kept)) {
            printf("    %s is written, and the package has no %s\n", written, name);
            f->same = false;
        }
    } else if (strcmp(name, "schema.json") != 0) { // What the rest is written from
        f->count++;
        if (!sys_exists(written)) {
            printf("    %s is no file purr writes\n", kept);
            f->same = false;
        } else if (!same_text(kept, written)) {
            f->same = false;
        }
    }
}

static bool same_folder(const char *kept, const char *written, int *count)
{
    package_folder f = {kept, written, false, 0, true};
    sys_list(kept, package_file, &f);
    f.written_side = true;
    sys_list(written, package_file, &f);
    *count = f.count;
    return f.same;
}

// A folder among the machine's temporary files that is this run's alone. Two checkouts run these tests at once (a
// landing's and a worker's), and a name both work out is a folder one empties while the other reads what it wrote.
static void temp_folder(char *out, const size_t size, const char *name)
{
    const char *base = sys_env("TEMP") ? sys_env("TEMP") : sys_env("TMPDIR") ? sys_env("TMPDIR") : "/tmp";
    snprintf(out, size, "%s/%s_%u", base, name, (unsigned)sys_pid());
}

PURR_TEST(unity_code_writes_the_samples_package)
{
    char dir[1024], from[1024], to[1024];
    temp_folder(dir, sizeof dir, "purr_unity_code_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(from, sizeof from, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(from, &size);
    PURR_REQUIRE(schema != NULL);
    size_t outline_size = 0;
    char *outline = sys_read_file(PURR_UNITY_SAMPLE_OUTLINE, &outline_size);
    PURR_REQUIRE(outline != NULL);
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    char records[1040];
    snprintf(records, sizeof records, "%s records", dir);
    PURR_REQUIRE(sys_mkdirs(records) && unity_code_components(records, schema, outline, NULL, 0, NULL));
    free(schema);
    // The game's data and Unity's side of it, each with its script's record; then a script and its record for each of
    // the schema's twelve components and singletons; and components.json, of all that's kept beside the project's build
    int top = 0, components = 0, kept = 0;
    const bool top_same = same_folder(PURR_UNITY_SAMPLE_PACKAGE, dir, &top);
    snprintf(from, sizeof from, "%s/Components", PURR_UNITY_SAMPLE_PACKAGE);
    snprintf(to, sizeof to, "%s/Components", dir);
    const bool components_same = same_folder(from, to, &components);
    const bool records_same = same_folder(PURR_UNITY_SAMPLE_RECORDS, records, &kept);
    PURR_CHECK(top_same);
    PURR_CHECK(components_same);
    PURR_CHECK(records_same);
    PURR_CHECK(top == 4);
    PURR_CHECK(components == 24);
    PURR_CHECK(kept == 1);
    if (!top_same || !components_same || !records_same) {
        printf("    The Sample's are what purr's writer made of its schema.json and of\n"
               "    %s\n"
               "    Where the writer changed on purpose, copy what this purr writes of them over the Sample's files, from\n"
               "    %s\n"
               "    %s\n", PURR_UNITY_SAMPLE_OUTLINE, dir, records);
        free(outline);
        return; // Left there to compare
    }
    // A stale component's script goes
    snprintf(to, sizeof to, "%s/Components/Gone.cs", dir);
    PURR_REQUIRE(sys_write_text(to, "// A component the game no longer has\n"));
    snprintf(from, sizeof from, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    schema = sys_read_file(from, &size);
    PURR_REQUIRE(schema != NULL);
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    free(schema);
    free(outline);
    PURR_CHECK(!sys_exists(to));
    sys_remove_tree(dir);
    sys_remove_tree(records);
}

// Every file under a folder, its subfolders' too: how many, how many of them C#, and each one's own check
typedef struct written_files {
    const char *dir;
    int files, scripts;
    uint64_t before; // A file written at or after it is counted in `rewritten`
    int rewritten, unsaid;
} written_files;

static void written_file(void *user, const char *name, const bool is_dir)
{
    written_files *w = user;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", w->dir, name);
    if (is_dir) {
        written_files inner = *w;
        inner.dir = path;
        inner.files = inner.scripts = inner.rewritten = inner.unsaid = 0;
        sys_list(path, written_file, &inner);
        w->files += inner.files;
        w->scripts += inner.scripts;
        w->rewritten += inner.rewritten;
        w->unsaid += inner.unsaid;
        return;
    }
    w->files++;
    if (sys_file_written(path) >= w->before) {
        printf("    %s was written again\n", path);
        w->rewritten++;
    }
    const size_t n = strlen(name);
    if (n < 3 || strcmp(name + n - 3, ".cs") != 0) return;
    w->scripts++;
    size_t size = 0;
    char *text = sys_read_file(path, &size);
    if (!text || size < sizeof UNITY_CODE_WORDS - 1 || memcmp(text, UNITY_CODE_WORDS, sizeof UNITY_CODE_WORDS - 1) != 0) {
        printf("    %s doesn't start with the words that say the folder is purr's\n", path);
        w->unsaid++;
    }
    free(text);
}

// Each C# file purr writes of a game starts with the words a developer reads where the folder doesn't compile after an
// upgrade (UNITY_CODE_WORDS: the folder is purr's, and the command that writes it again), the first line of which the
// package's editor tells purr's files by. And the same game written again by the same purr touches no file: Unity
// compiles the folder again whenever one is written.
PURR_TEST(unity_code_files_say_the_folder_is_purrs_and_are_written_once)
{
    char dir[1024], from[1024];
    temp_folder(dir, sizeof dir, "purr_unity_words_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(from, sizeof from, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0, outline_size = 0;
    char *schema = sys_read_file(from, &size);
    char *outline = sys_read_file(PURR_UNITY_SAMPLE_OUTLINE, &outline_size);
    PURR_REQUIRE(schema && outline);
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    // The words' first line names the folder, as the editor looks for it
    PURR_CHECK(strncmp(UNITY_CODE_WORDS, "// Packages/dev.purrnet.cheetah.generated is purr's", 51) == 0);
    sys_sleep_ms(50); // A file written from here on has a later time than this
    const uint64_t before = sys_time();
    sys_sleep_ms(50);
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    written_files w = {dir, 0, 0, before, 0, 0};
    sys_list(dir, written_file, &w);
    PURR_CHECK(w.scripts == 14); // PurrGame.cs, PurrGameData.cs and twelve components' scripts
    PURR_CHECK(w.files == 28);   // ...with each one's .meta
    PURR_CHECK(w.unsaid == 0);
    PURR_CHECK(w.rewritten == 0);
    // ...and from the declarations alone (a game that doesn't build), which adds and takes nothing away
    PURR_REQUIRE(unity_code_add(dir, schema, outline, NULL, 0));
    written_files a = {dir, 0, 0, before, 0, 0};
    sys_list(dir, written_file, &a);
    PURR_CHECK(a.rewritten == 0);
    free(schema);
    free(outline);
    sys_remove_tree(dir);
}

// Each type has one data struct, which game C# and scripts share (PurrGameData.cs: PurrNet.Cheetah.Game.Ball, its fields in Purr's
// C# API's types, Purr's marker interface, [Default]s, read by a reader PurrTypes.Data registers), and Unity's side in
// PurrNet.Cheetah.Authoring (the component Add Component offers, live singletons, events, commands). A type the game's C#
// declares (its Purr from Library/Purr/csharp/, as the outline names its file) is the project's own struct: no data
// struct, but Unity's side as any. Purr's own (no declaration in the outline) are PurrNet.Cheetah.Api's. Here the Sample's Spinner
// and Trail are taken as C#'s, and Ball, which holds a Trail, as Purr's.
PURR_TEST(unity_code_writes_one_data_struct_a_type)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_csharp_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(path, &size);
    PURR_REQUIRE(schema != NULL);
    static const char outline[] =
        "{\"declarations\": [\n"
        "  {\"kind\": \"component\", \"name\": \"Spinner\", \"file\": \"Library/Purr/csharp/Game.purr\", \"line\": 1, \"column\": 1},\n"
        "  {\"kind\": \"struct\", \"name\": \"Trail\", \"file\": \"Library/Purr/csharp/Game.purr\", \"line\": 7, \"column\": 1},\n"
        "  {\"kind\": \"component\", \"name\": \"Ball\", \"file\": \"Purr/Bounce.purr\", \"line\": 9, \"column\": 1},\n"
        "  {\"kind\": \"singleton\", \"name\": \"Extras\", \"file\": \"Purr/Bounce.purr\", \"line\": 30, \"column\": 1},\n"
        "  {\"kind\": \"event\", \"name\": \"Bounced\", \"file\": \"Purr/Bounce.purr\", \"line\": 40, \"column\": 1},\n"
        "  {\"kind\": \"command\", \"name\": \"Say\", \"file\": \"Purr/Bounce.purr\", \"line\": 50, \"column\": 1},\n"
        "  {\"kind\": \"singleton\", \"name\": \"Plates\", \"local\": true, \"file\": \"Purr/Bounce.purr\", \"line\": 60, \"column\": 1},\n"
        "  {\"kind\": \"struct\", \"name\": \"PlateCorner\", \"file\": \"Purr/Bounce.purr\", \"line\": 65, \"column\": 1},\n"
        "  {\"kind\": \"singleton\", \"name\": \"Depths\", \"local\": true, \"file\": \"Purr/Bounce.purr\", \"line\": 70, \"column\": 1}\n"
        "], \"csharpHelpers\": \"namespace PurrNet.Cheetah.Game.Combat { public static class Combat { "
        "public static int CalculateDamage(int damage) => throw new System.InvalidOperationException(); } }\\n\"}\n";
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    free(schema);
    // Unity's side of every component, the C#'s too
    snprintf(path, sizeof path, "%s/Components/Spinner.cs", dir);
    char *spinner = sys_read_file(path, &size);
    PURR_CHECK(spinner && strstr(spinner, "namespace PurrNet.Cheetah.Authoring\n") && strstr(spinner, "public sealed partial class Spinner : global::PurrNet.Cheetah.Unity.PurrComponent"));
    free(spinner);
    snprintf(path, sizeof path, "%s/Components/Ball.cs", dir);
    char *ball = sys_read_file(path, &size);
    PURR_CHECK(ball && strstr(ball, "public sealed partial class Ball : global::PurrNet.Cheetah.Unity.PurrComponent")
               && strstr(ball, "global::PurrNet.Cheetah.Authoring.Trail trail"));
    free(ball);
    snprintf(path, sizeof path, "%s/PurrGame.cs", dir);
    char *types = sys_read_file(path, &size);
    PURR_REQUIRE(types != NULL);
    PURR_CHECK(strstr(types, "\"Ball\", typeof(global::PurrNet.Cheetah.Authoring.Ball)") != NULL);
    PURR_CHECK(strstr(types, "\"Spinner\", typeof(global::PurrNet.Cheetah.Authoring.Spinner)") != NULL);
    PURR_CHECK(strstr(types, "global::PurrNet.Cheetah.Unity.PurrTypes.Data<global::PurrNet.Cheetah.Game.Ball>(\"Ball\", ") != NULL);
    // ...with what reads its local fields, from its local part (Ball local)
    const char *ball_data = strstr(types, "Data<global::PurrNet.Cheetah.Game.Ball>(");
    const char *ball_local = ball_data ? strstr(ball_data, ", global::PurrNet.Cheetah.Authoring.PurrGameData.ReadLocal") : NULL;
    PURR_CHECK(ball_local && ball_local < strchr(ball_data, '\n'));
    PURR_CHECK(strstr(types, "Data<global::PurrNet.Cheetah.Game.Plates>(\"Plates\", ") != NULL);
    PURR_CHECK(!strstr(types, "Data<global::PurrNet.Cheetah.Game.Spinner>") && !strstr(types, "Data<global::PurrNet.Cheetah.Game.Trail>"));
    // ...and what writes them: a local part's fields and what tells match fields apart, a local singleton whole
    const char *ball_writes = strstr(types, "PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Ball>(null, global::PurrNet.Cheetah.Authoring.PurrGameData.PutLocal");
    const char *ball_changed = ball_writes ? strstr(ball_writes, ", global::PurrNet.Cheetah.Authoring.PurrGameData.Changed") : NULL;
    PURR_CHECK(ball_changed && ball_changed < strchr(ball_writes, '\n'));
    const char *plates_writes = strstr(types, "PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Plates>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put");
    const char *plates_end = plates_writes ? strstr(plates_writes, ", null, null);\n") : NULL;
    PURR_CHECK(plates_end && plates_end < strchr(plates_writes, '\n'));
    // An enum stored as a byte (`enum Voxel : byte`) is one in C# too, so a grid's cells are its size; an int's stays one
    PURR_CHECK(strstr(types, "    public enum Voxel : byte\n") != NULL);
    PURR_CHECK(strstr(types, "    public enum Mood : int\n") != NULL);
    free(types);
    // The data structs: Purr's, never the C#'s
    snprintf(path, sizeof path, "%s/PurrGameData.cs", dir);
    char *data = sys_read_file(path, &size);
    PURR_CHECK(data && strstr(data, "public static int CalculateDamage(int damage)"));
    PURR_REQUIRE(data != NULL);
    PURR_CHECK(strstr(data, "    public partial struct Ball : global::PurrNet.Cheetah.IComponent\n    {\n") != NULL);
    PURR_CHECK(strstr(data, "        public global::Unity.Mathematics.float3 velocity;\n") != NULL);
    PURR_CHECK(strstr(data, "        [global::PurrNet.Cheetah.Default(1f, 1f, 1f, 1f)] public global::UnityEngine.Color color;\n") != NULL
               || strstr(data, "public global::UnityEngine.Color color;\n") != NULL);
    PURR_CHECK(strstr(data, "        [global::PurrNet.Cheetah.Local] public int heard;\n") != NULL);
    PURR_CHECK(strstr(data, "public partial struct Extras : global::PurrNet.Cheetah.ISingleton\n") != NULL);
    PURR_CHECK(strstr(data, "        public global::PurrNet.Cheetah.Entity bonus;\n") != NULL);
    PURR_CHECK(strstr(data, "        public string said;\n") != NULL);
    PURR_CHECK(strstr(data, "        public global::System.Collections.Generic.HashSet<global::PurrNet.PlayerID> speakers;\n") != NULL);
    PURR_CHECK(strstr(data, "        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Entity> crowd;\n") != NULL);
    PURR_CHECK(strstr(data, "public partial struct Bounced : global::PurrNet.Cheetah.IEvent\n") != NULL);
    PURR_CHECK(strstr(data, "public partial struct Say\n") != NULL);
    // Its C# struct is the game's: no field naming it, and no struct of its
    PURR_CHECK(!strstr(data, "struct Spinner") && !strstr(data, "struct Trail") && !strstr(data, " trail;"));
    // What reads them
    PURR_CHECK(strstr(data, "            into.said = v->said.Read(packet, into.said);\n") != NULL);
    PURR_CHECK(strstr(data, "            into.bonus = new global::PurrNet.Cheetah.Entity(v->bonus.birth, v->bonus.lineage);\n") != NULL);
    PURR_CHECK(strstr(data, "            into.velocity = global::PurrNet.Cheetah.Unity.PurrConvert.Bits<global::UnityEngine.Vector3, global::Unity.Mathematics.float3>(v->velocity);\n") != NULL);
    // A grid: into PurrNet.Cheetah.Api's Grid2, which the package's runtime fills
    PURR_CHECK(strstr(data, "        public global::PurrNet.Cheetah.Grid2<byte> board;\n") != NULL);
    PURR_CHECK(strstr(data, "            into.board = global::PurrNet.Cheetah.Unity.PurrGameRead.Grid2<byte, byte>(packet, runner, v->board.handle, (e0, p0, r0) => e0, into.board);\n") != NULL);
    // Local fields, from the local part's value: Unity's own objects read back from the runner's table
    PURR_CHECK(strstr(data, "        [global::PurrNet.Cheetah.Local] public global::UnityEngine.Mesh badge;\n") != NULL);
    PURR_CHECK(strstr(data, "        [global::PurrNet.Cheetah.Local] public global::UnityEngine.Material badgeLook;\n") != NULL);
    PURR_CHECK(strstr(data, "        [global::PurrNet.Cheetah.Local] public global::UnityEngine.AudioClip chime;\n") != NULL);
    PURR_CHECK(!strstr(data, "global::PurrNet.Cheetah.Texture") && !strstr(data, "global::PurrNet.Cheetah.RenderTarget")
               && !strstr(data, "global::PurrNet.Cheetah.DepthTexture") && !strstr(data, "global::PurrNet.Cheetah.Font"));
    const char *local = strstr(data, " ReadLocal");
    PURR_CHECK(local && strstr(local, "            var v = (global::PurrNet.Cheetah.Authoring.BallLocal*)bytes;\n"));
    PURR_CHECK(local && strstr(local, "            into.heard = v->heard;\n"));
    PURR_CHECK(local && strstr(local, "            into.badge = global::PurrNet.Cheetah.Unity.PurrRunner.UnityObject<global::UnityEngine.Mesh>(runner, *(ulong*)v->badge);\n"));
    // What scripts write (PurrEntity.Set): the local part's fields, each into its place, Unity's objects
    // handed over by their places, and what tells the match fields apart; a struct's, whole, and its sameness
    const char *put = strstr(data, " PutLocal");
    PURR_CHECK(put && strstr(put, "            *(int*)(into + 0) = value.heard;\n"));
    PURR_CHECK(put && strstr(put, "            *(ulong*)(into + 56) = writer.Object(56u, value.badge);\n"));
    PURR_CHECK(!strstr(data, "PurrGameWrite.Texture") && !strstr(data, "PutTexture"));
    const char *changed = strstr(data, " Changed");
    PURR_CHECK(changed && strstr(changed, "            if (!(value.velocity.Equals(now.velocity))) return \"velocity\";\n"));
    const char *changed_end = changed ? strstr(changed, "return null;") : NULL;
    const char *heard = changed ? strstr(changed, "value.heard") : NULL;
    PURR_CHECK(changed_end && (!heard || heard > changed_end)); // Match fields alone
    PURR_CHECK(strstr(data, "(in global::PurrNet.Cheetah.Game.Plates value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)") != NULL);
    // ...and a T?: its value and whether it has one, read as C#'s and written back
    PURR_CHECK(strstr(data, "            into.best = (v->best[4] != 0 ? (int?)(*(int*)v->best) : null);\n") != NULL);
    PURR_CHECK(strstr(data, "            { if (value.best is int s0) { *(int*)(into + 96) = s0; (into + 96)[4] = 1; } else { for (var z0 = 0; z0 < 8; "
                            "z0++) (into + 96)[z0] = 0; } }\n") != NULL);
    // A wholly local singleton: its data struct, [Local]
    PURR_CHECK(strstr(data, "    [global::PurrNet.Cheetah.Local]\n    public partial struct Plates : global::PurrNet.Cheetah.ISingleton\n") != NULL);
    PURR_CHECK(strstr(data, "        public global::System.Collections.Generic.List<global::PurrNet.Cheetah.Game.PlateCorner> corners;\n") != NULL);
    PURR_CHECK(strstr(data, "    [global::PurrNet.Cheetah.Local]\n    public partial struct Depths : global::PurrNet.Cheetah.ISingleton\n") != NULL);
    // A list of a data struct: each element read into the one read before, so its text and containers are filled
    PURR_CHECK(strstr(data, "(e0, p0, r0, h0) => global::PurrNet.Cheetah.Authoring.PurrGameData.Read") != NULL);
    free(data);
    sys_remove_tree(dir);
}
// A build of the declarations alone (unity_code_add) leaves out what only code gives entities: the Sample's schema with
// Owner no component of it. Owner's script stays, and PurrGame.cs writes no struct Owner beside that class, which C#
// refused (CS0261)
PURR_TEST(unity_code_adds_no_struct_beside_a_kept_component)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_kept_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(path, &size);
    PURR_REQUIRE(schema != NULL);
    PURR_REQUIRE(unity_code_write(dir, schema, NULL, NULL, 0));
    // Owner, the first component listed, no component: its number written over with spaces ([   11,...)
    char *listed = strstr(schema, "\"components\":[");
    PURR_REQUIRE(listed != NULL);
    for (char *at = listed + strlen("\"components\":["); *at >= '0' && *at <= '9'; at++) *at = ' ';
    PURR_REQUIRE(strstr(listed, "[ ") == listed + strlen("\"components\":") && strstr(listed, ",") != NULL);
    // ...and its comma, so the list is the rest
    *strchr(listed, ',') = ' ';
    PURR_REQUIRE(unity_code_add(dir, schema, NULL, NULL, 0));
    free(schema);
    snprintf(path, sizeof path, "%s/Components/Owner.cs", dir);
    PURR_CHECK(sys_exists(path));
    snprintf(path, sizeof path, "%s/PurrGame.cs", dir);
    char *types = sys_read_file(path, &size);
    PURR_REQUIRE(types != NULL);
    PURR_CHECK(!strstr(types, "partial struct Owner"));
    free(types);
    sys_remove_tree(dir);
}

// A package's unity.json (tests/unity_rules) in the C# of its components: a field of its own hidden, one that this game
// doesn't have passed over (wound?), a component of its own kept from Add Component, a shape for the Scene view, and a
// field by the scale shown in Play divided by it. A unity.json with rules purr doesn't read, or that hides a field the
// component doesn't have without that ?, is an error.
PURR_TEST(unity_code_writes_a_packages_rules)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_rules_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(path, &size);
    PURR_REQUIRE(schema != NULL);
    const unity_package rules[] = {{PURR_UNITY_RULES_PACKAGE, "Rules"}};
    PURR_REQUIRE(unity_code_write(dir, schema, NULL, rules, 1));
    snprintf(path, sizeof path, "%s/Components/Spinner.cs", dir);
    char *spinner = sys_read_file(path, &size);
    PURR_REQUIRE(spinner != NULL);
    PURR_CHECK(strstr(spinner, "    [global::UnityEngine.AddComponentMenu(\"PurrNet Cheetah/Spinner\")]\n"
                               "    [global::UnityEngine.DisallowMultipleComponent]\n"
                               "    [global::UnityEngine.Icon(global::PurrNet.Cheetah.Unity.PurrIcon.Component)]\n"
                               "    [global::PurrNet.Cheetah.Unity.PurrShape(\"sphere\", \"speed\", \"\", \"\")]\n") != NULL);
    PURR_CHECK(strstr(spinner, "        [global::UnityEngine.Tooltip(\"By the GameObject's scale, as a collider's size is\")]\n"
                               "        public float speed = 1f;\n") != NULL);
    PURR_CHECK(strstr(spinner, "        [global::UnityEngine.HideInInspector] // Its package's own\n"
                               "        public int badge = 83;\n") != NULL);
    PURR_CHECK(strstr(spinner, "            this.speed = global::PurrNet.Cheetah.Unity.PurrScale.Unscale(this.speed, transform, global::PurrNet.Cheetah.Unity.PurrScale.By.LargestScale);\n") != NULL);
    free(spinner);
    snprintf(path, sizeof path, "%s/Components/Owner.cs", dir);
    char *owner = sys_read_file(path, &size);
    PURR_CHECK(owner && strstr(owner, "    [global::UnityEngine.AddComponentMenu(\"\")]\n") != NULL && !strstr(owner, "Purr/Owner"));
    free(owner);
    // A capsule without its height
    char bad[1024];
    snprintf(bad, sizeof bad, "%s/bad", dir);
    PURR_REQUIRE(sys_mkdirs(bad));
    snprintf(path, sizeof path, "%s/unity.json", bad);
    PURR_REQUIRE(sys_write_text(path, "{\"components\": {\"Spinner\": {\"shape\": {\"capsule\": \"speed\"}}}}\n"));
    const unity_package wrong[] = {{bad, "Bad"}};
    PURR_CHECK(!unity_code_write(dir, schema, NULL, wrong, 1));
    PURR_REQUIRE(sys_write_text(path, "{\"components\": {\"Spinner\": {\"hidden\": [\"wound\"]}}}\n"));
    PURR_CHECK(!unity_code_write(dir, schema, NULL, wrong, 1));
    free(schema);
    sys_remove_tree(dir);
}

static char *read_written(const char *dir, const char *file)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, file);
    size_t size = 0;
    return sys_read_file(path, &size);
}

static bool exists_written(const char *dir, const char *file)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, file);
    return sys_exists(path);
}

// Whether a unity.json of `text` beside the physics fixture's game is refused
static bool refused(const char *dir, const char *schema, const char *outline, const char *text)
{
    char bad[1024], path[1024];
    snprintf(bad, sizeof bad, "%s/bad", dir);
    sys_remove_tree(bad);
    if (!sys_mkdirs(bad)) return false;
    snprintf(path, sizeof path, "%s/unity.json", bad);
    if (!sys_write_text(path, text)) return false;
    const unity_package wrong[] = {{bad, "Bad"}};
    return !unity_code_write(dir, schema, outline, wrong, 1);
}

// The physics packages' rules (their real unity.json files, over tests/unity_rules_physics: the schema and outline
// purr writes for a game listing box3d and box2d, cut to their components the rules name): a [Native] field is no C#
// field and isn't authored; a part's shapes, and anything whose field places it on its body, are shown in Play from
// where the body is; a mesh's lists are filled from a Mesh and drawn by their scale; a shape's points are shown in the
// GameObject's own space, and drawn as an outline; a joint's anchors and a height field are drawn; a field read back
// is written in Play, never authored. A rule naming a component or a field the game hasn't, or points of another type,
// is an error.
PURR_TEST(unity_code_writes_a_physics_packages_rules)
{
    char dir[1024];
    temp_folder(dir, sizeof dir, "purr_unity_physics_rules_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    char *schema = read_written(PURR_UNITY_RULES_PHYSICS, "schema.json");
    char *outline = read_written(PURR_UNITY_RULES_PHYSICS, "outline.json");
    PURR_REQUIRE(schema && outline);
    const unity_package rules[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    PURR_REQUIRE(unity_code_write(dir, schema, outline, rules, 2));
    char *body = read_written(dir, "Components/Box3D/Body.cs");
    PURR_CHECK(body && strstr(body, "public float gravityScale = 1f;") != NULL && strstr(body, "        public long id") == NULL);
    free(body);
    char *part = read_written(dir, "Components/Box3D/Part.cs");
    PURR_CHECK(part && strstr(part, "    [global::PurrNet.Cheetah.Unity.PurrPart(\"of\")]\n") != NULL && strstr(part, "        public long box") == NULL);
    // ...and gives its body's GameObject itself, which the shapes beside it ask each frame
    PURR_CHECK(part && strstr(part, " : global::PurrNet.Cheetah.Unity.PurrComponent, global::PurrNet.Cheetah.Unity.IPurrPart\n") != NULL
               && strstr(part, "        global::UnityEngine.GameObject global::PurrNet.Cheetah.Unity.IPurrPart.PurrPartOf => of;\n") != NULL);
    free(part);
    char *sphere = read_written(dir, "Components/Box3D/Sphere.cs");
    PURR_CHECK(sphere && strstr(sphere, "            this.offset = global::PurrNet.Cheetah.Unity.PurrParts.Placed(this.offset, this, global::PurrNet.Cheetah.Unity.PurrScale.By.Scale);\n") != NULL
               && strstr(sphere, "            this.radius = global::PurrNet.Cheetah.Unity.PurrScale.Unscale(this.radius, transform, global::PurrNet.Cheetah.Unity.PurrScale.By.LargestScale);\n") != NULL);
    free(sphere);
    // A component named as one of Unity's own (MeshCollider, Joint, CharacterController) has its package's name
    // before it in C#: Unity says of a script with such a name that AddComponent won't work with it, at every load of
    // the scripts. Its Purr name, its menu's path and its script's GUID are as they were (unity_names.h)
    char *mesh = read_written(dir, "Components/Box3D/Box3DMeshCollider.cs");
    PURR_CHECK(mesh && strstr(mesh, "public global::System.Collections.Generic.List<global::UnityEngine.Vector3> vertices") != NULL
               && strstr(mesh, "            this.offset = global::PurrNet.Cheetah.Unity.PurrParts.Placed(this.offset, this, global::PurrNet.Cheetah.Unity.PurrScale.By.Scale);\n") != NULL);
    PURR_CHECK(mesh && strstr(mesh, "    public sealed partial class Box3DMeshCollider : global::PurrNet.Cheetah.Unity.PurrComponent") != NULL
               && strstr(mesh, "    [global::UnityEngine.AddComponentMenu(\"PurrNet Cheetah/Box3D/MeshCollider\")]\n") != NULL
               && strstr(mesh, "\"Box3D.MeshCollider\"") != NULL);
    free(mesh);
    char mesh_guid[33];
    unity_code_guid("Box3D.MeshCollider", mesh_guid);
    char *mesh_meta = read_written(dir, "Components/Box3D/Box3DMeshCollider.cs.meta");
    PURR_CHECK(mesh_meta && strstr(mesh_meta, mesh_guid) != NULL);
    free(mesh_meta);
    PURR_CHECK(!exists_written(dir, "Components/Box3D/MeshCollider.cs") && !exists_written(dir, "Components/Box3D/Joint.cs")
               && !exists_written(dir, "Components/Box2D/Joint.cs"));
    char *joint = read_written(dir, "Components/Box3D/Box3DJoint.cs");
    PURR_CHECK(joint && strstr(joint, "        [global::System.NonSerialized, global::PurrNet.Cheetah.Unity.PurrReadBack] public global::UnityEngine.Vector3 force;\n") != NULL
               && strstr(joint, "    [global::PurrNet.Cheetah.Unity.PurrJoint(\"a\", \"b\", \"anchorA\", \"anchorB\", \"rotationA\", \"rotationB\")]\n") != NULL);
    free(joint);
    char *joint2 = read_written(dir, "Components/Box2D/Box2DJoint.cs");
    PURR_CHECK(joint2 && strstr(joint2, "    [global::PurrNet.Cheetah.Unity.PurrJoint(\"a\", \"b\", \"anchorA\", \"anchorB\", \"angleA\", \"angleB\")]\n") != NULL);
    free(joint2);
    // ...and no script that is left has a class Unity would say that of
    char *game = read_written(dir, "PurrGame.cs");
    PURR_CHECK(game && strstr(game, "typeof(global::PurrNet.Cheetah.Authoring.Box3D.Box3DMeshCollider)") != NULL
               && strstr(game, "Authoring.Box3D.MeshCollider)") == NULL && strstr(game, "Authoring.Box3D.Joint)") == NULL);
    free(game);
    char *field = read_written(dir, "Components/Box3D/HeightFieldCollider.cs");
    PURR_CHECK(field && strstr(field, "public global::System.Collections.Generic.List<float> heights") != NULL);
    free(field);
    char *capsule = read_written(dir, "Components/Box2D/Capsule.cs");
    PURR_CHECK(capsule && strstr(capsule, "    [global::PurrNet.Cheetah.Unity.PurrOutline(new[] { \"a\", \"b\" }, \"radius\", \"\", false, false)]\n") != NULL
               && strstr(capsule, "            this.a = global::PurrNet.Cheetah.Unity.PurrParts.Points(this.a, this);\n") != NULL
               && strstr(capsule, "            this.radius = global::PurrNet.Cheetah.Unity.PurrScale.Unscale(this.radius, transform, global::PurrNet.Cheetah.Unity.PurrScale.By.LargestScaleXY);\n") != NULL);
    free(capsule);
    char *polygon = read_written(dir, "Components/Box2D/Polygon.cs");
    PURR_CHECK(polygon && strstr(polygon, "    [global::PurrNet.Cheetah.Unity.PurrOutline(new[] { \"points\" }, \"radius\", \"\", true, true)]\n") != NULL
               && strstr(polygon, "            this.points = global::PurrNet.Cheetah.Unity.PurrParts.Points(this.points, this);\n") != NULL);
    free(polygon);
    char *chain = read_written(dir, "Components/Box2D/Chain.cs");
    PURR_CHECK(chain && strstr(chain, "    [global::PurrNet.Cheetah.Unity.PurrOutline(new[] { \"points\" }, \"\", \"loop\", false, false)]\n") != NULL);
    free(chain);
    // components.json: what the converter bakes, none of the native or read back fields (Value keeps the layout)
    PURR_REQUIRE(unity_code_components(dir, schema, outline, rules, 2, NULL));
    char *map = read_written(dir, "components.json");
    PURR_CHECK(map && strstr(map, "{\"name\": \"Box3D.Body\", \"guid\": ") != NULL && strstr(map, "\"id\"") == NULL
               && strstr(map, "\"box\"") == NULL && strstr(map, "\"force\"") == NULL && strstr(map, "\"vertices\"") != NULL);
    free(map);
    // Rules of a component the game hasn't (one its package had once), of a field it hasn't, and a part of no body
    PURR_CHECK(refused(dir, schema, outline, "{\"components\": {\"Box3D.BoxMade\": {\"hidden\": true}}}\n"));
    PURR_CHECK(refused(dir, schema, outline, "{\"components\": {\"Box3D.Joint\": {\"readBack\": [\"forces\"]}}}\n"));
    PURR_CHECK(refused(dir, schema, outline, "{\"components\": {\"Box3D.Part\": {\"part\": {\"of\": \"of\", \"body\": \"Box3D.Corpse\"}}}}\n"));
    // Points of a number, a joint without its anchors, an outline without its points
    PURR_CHECK(refused(dir, schema, outline, "{\"components\": {\"Box2D.Polygon\": {\"points\": [\"radius\"]}}}\n"));
    PURR_CHECK(refused(dir, schema, outline, "{\"components\": {\"Box3D.Joint\": {\"joint\": {\"a\": \"a\", \"b\": \"b\"}}}}\n"));
    PURR_CHECK(refused(dir, schema, outline, "{\"components\": {\"Box2D.Chain\": {\"outline\": {\"closed\": true}}}}\n"));
    free(schema);
    free(outline);
    sys_remove_tree(dir);
}

// A JSON string's inside: backslashes and quotes escaped
static void json_inside(char *out, const size_t size, const char *s)
{
    size_t n = 0;
    for (; *s && n + 2 < size; s++) {
        if (*s == '\\' || *s == '"') out[n++] = '\\';
        out[n++] = *s;
    }
    out[n] = '\0';
}

// Has `text` all of `wanted`, printing what it has where it hasn't
static bool holds(const char *text, const char *wanted)
{
    if (text && strstr(text, wanted)) return true;
    printf("    wanted:\n%s\n    in:\n%s\n", wanted, text ? text : "(nothing)");
    return false;
}

// The Purr doc comments and where each type is declared, from the outline, in the C#'s XML docs (Rider's and Visual
// Studio's hovers): a component's, its fields' (its local ones' too), a struct's, an event's, an enum's and its
// members', with XML's characters escaped; a package's type named by its package's folder; purr's own (Library/Purr)
// with none.
PURR_TEST(unity_code_writes_purrs_docs_and_where_each_type_is)
{
    const char *base = sys_env("TEMP") ? sys_env("TEMP") : sys_env("TMPDIR") ? sys_env("TMPDIR") : "/tmp";
    char project[1024], dir[1024], package[1024], library[1024], escaped_package[1200], escaped_library[1200];
    temp_folder(project, sizeof project, "purr_unity_docs_test");
    snprintf(dir, sizeof dir, "%s/Packages/dev.purrnet.cheetah.generated", project);
    snprintf(package, sizeof package, "%s/packages/box3d", base);
    snprintf(library, sizeof library, "Library/Purr/Unity.purr"); // As purr unity names its own
    sys_remove_tree(project);
    PURR_REQUIRE(sys_mkdirs(dir));
    char *schema = read_written(PURR_UNITY_NAMES, "schema.json");
    PURR_REQUIRE(schema != NULL);
    char body[1200];
    snprintf(body, sizeof body, "%s/body.purr", package);
    json_inside(escaped_package, sizeof escaped_package, body);
    json_inside(escaped_library, sizeof escaped_library, library);
    char outline[8192];
    snprintf(outline, sizeof outline,
             "{\"declarations\": [\n"
             "  {\"kind\": \"struct\", \"name\": \"Trail\", \"file\": \"Purr/combat.purr\", \"line\": 2, \"column\": 8, \"fields\": "
             "[{\"name\": \"length\", \"type\": \"float\", \"line\": 2, \"doc\": \"In metres\"}]},\n"
             "  {\"kind\": \"component\", \"name\": \"Combat.Health\", \"file\": \"Purr/combat.purr\", \"line\": 6, \"column\": 11, "
             "\"doc\": \"Health & armor, <b>not</b> shields\\nTwo lines\", \"fields\": [{\"name\": \"hp\", \"type\": \"int\", \"line\": 8, "
             "\"doc\": \"Hit points\"}, {\"name\": \"armor\", \"type\": \"float\", \"line\": 9}, {\"name\": \"trail\", \"type\": \"Trail\", \"line\": 10}, "
             "{\"name\": \"heard\", \"type\": \"int\", \"line\": 11, \"local\": true, \"doc\": \"Times this machine heard it\"}]},\n"
             "  {\"kind\": \"event\", \"name\": \"Hit\", \"file\": \"Purr/combat.purr\", \"line\": 14, \"column\": 7, \"fields\": "
             "[{\"name\": \"damage\", \"type\": \"int\", \"line\": 14}]},\n"
             "  {\"kind\": \"component\", \"name\": \"Box3D.Body\", \"file\": \"%s\", \"line\": 3, \"column\": 11, \"doc\": \"A body\"},\n"
             "  {\"kind\": \"singleton\", \"name\": \"Extras\", \"file\": \"%s\", \"line\": 3, \"column\": 11, "
             "\"doc\": \"purr's own\", \"fields\": [{\"name\": \"score\", \"type\": \"int\", \"line\": 3, \"doc\": \"purr's own\"}]},\n"
             "  {\"kind\": \"singleton\", \"name\": \"SceneLoads.Scenes\", \"file\": \"<purr>/scenes.purr\", \"line\": 5, \"column\": 15, "
             "\"doc\": \"purr's own\", \"fields\": [{\"name\": \"current\", \"type\": \"int\", \"line\": 7, \"doc\": \"purr's own\"}]},\n"
             "  {\"kind\": \"enum\", \"name\": \"Mode\", \"file\": \"Purr/combat.purr\", \"line\": 16, \"column\": 6, \"doc\": \"How it feels\", "
             "\"members\": [\"Calm\", \"Angry\"], \"memberDocs\": [\"\", \"Shouting\"]}\n"
             "]}\n",
             escaped_package, escaped_library);
    const unity_package packages[] = {{package, "Box3D"}};
    PURR_REQUIRE(unity_code_write(dir, schema, outline, packages, 1));
    char *health = read_written(dir, "Components/Combat/Health.cs");
    PURR_CHECK(holds(health, "    // Purr's component Combat.Health: its fields as authored outside Play, its entity's values in Play (PurrComponent)\n"
                             "    /// <summary>\n"
                             "    /// Health &amp; armor, &lt;b&gt;not&lt;/b&gt; shields\n"
                             "    /// Two lines\n"
                             "    /// <para>Purr's component Combat.Health, declared in Assets/Purr/combat.purr.</para>\n"
                             "    /// </summary>\n"
                             "    [global::UnityEngine.AddComponentMenu(\"PurrNet Cheetah/Combat/Health\")]\n"));
    PURR_CHECK(holds(health, "        /// <summary>Hit points</summary>\n        public int hp;\n        public float armor;\n"));
    PURR_CHECK(holds(health, "        /// <summary>Times this machine heard it</summary>\n        [global::System.NonSerialized] public int heard;\n"));
    free(health);
    char *body_cs = read_written(dir, "Components/Box3D/Body.cs");
    PURR_CHECK(holds(body_cs, "    /// <summary>\n    /// A body\n    /// <para>Purr's component Box3D.Body, declared in the Box3D package's body.purr.</para>\n"
                              "    /// </summary>\n"));
    free(body_cs);
    char *types = read_written(dir, "PurrGame.cs");
    PURR_CHECK(holds(types, "    // Purr's struct Trail, as Unity code has it\n"
                            "    /// <summary>\n    /// <para>Purr's struct Trail, declared in Assets/Purr/combat.purr.</para>\n    /// </summary>\n"
                            "    [global::System.Serializable]\n"));
    PURR_CHECK(holds(types, "        /// <summary>In metres</summary>\n        public float length;\n"));
    PURR_CHECK(holds(types, "    /// <para>Purr's event Hit, declared in Assets/Purr/combat.purr.</para>\n"));
    PURR_CHECK(holds(types, "    /// <summary>\n    /// How it feels\n    /// <para>Purr's enum Mode, declared in Assets/Purr/combat.purr.</para>\n"
                            "    /// </summary>\n    public enum Mode : int\n    {\n        Calm = 0,\n"
                            "        /// <summary>Shouting</summary>\n        Angry = 1,\n"));
    PURR_CHECK(types && !strstr(types, "purr's own")); // Library/Purr's declarations are purr's, and purrc's own, with none
    // Written again from the same, nothing changes
    char *before = read_written(dir, "Components/Combat/Health.cs");
    PURR_REQUIRE(unity_code_write(dir, schema, outline, packages, 1));
    char *after = read_written(dir, "Components/Combat/Health.cs");
    PURR_CHECK(before && after && strcmp(before, after) == 0);
    free(before);
    free(after);
    free(types);
    free(schema);
    sys_remove_tree(project);
}

// A `flags enum` (the outline says "flags") is [Flags] in the C# written for it, so Unity's Inspector lets several of
// its members be ticked, and components.json says so too, so the bake writes a value that is several together
// (unity_assets_test.c, unity_components_as_purr_components). An enum the outline says nothing of is neither.
PURR_TEST(unity_code_marks_a_flags_enum)
{
    char project[1024], dir[1024];
    temp_folder(project, sizeof project, "purr_unity_flags_test");
    snprintf(dir, sizeof dir, "%s/Packages/dev.purrnet.cheetah.generated", project);
    sys_remove_tree(project);
    PURR_REQUIRE(sys_mkdirs(dir));
    char *schema = read_written(PURR_UNITY_NAMES, "schema.json");
    PURR_REQUIRE(schema != NULL);
    static const char plain[] = "{\"declarations\": [\n  {\"kind\": \"enum\", \"name\": \"Mode\", \"file\": \"Purr/combat.purr\", "
                                "\"line\": 16, \"column\": 6, \"members\": [\"Calm\", \"Angry\"]}\n]}\n";
    static const char flags[] = "{\"declarations\": [\n  {\"kind\": \"enum\", \"name\": \"Mode\", \"file\": \"Purr/combat.purr\", "
                                "\"line\": 16, \"column\": 6, \"flags\": true, \"members\": [\"Calm\", \"Angry\"]}\n]}\n";
    PURR_REQUIRE(unity_code_write(dir, schema, plain, NULL, 0) && unity_code_components(dir, schema, plain, NULL, 0, NULL));
    char *types = read_written(dir, "PurrGame.cs");
    char *map = read_written(dir, "components.json");
    PURR_CHECK(types && strstr(types, "    public enum Mode : int\n") && !strstr(types, "System.Flags"));
    PURR_CHECK(map && strstr(map, "{\"name\": \"Mode\", \"members\": [") && !strstr(map, "\"flags\""));
    free(types);
    free(map);
    PURR_REQUIRE(unity_code_write(dir, schema, flags, NULL, 0) && unity_code_components(dir, schema, flags, NULL, 0, NULL));
    types = read_written(dir, "PurrGame.cs");
    map = read_written(dir, "components.json");
    PURR_CHECK(types && strstr(types, "    [global::System.Flags]\n    public enum Mode : int\n    {\n        Calm = 0,\n"));
    PURR_CHECK(map && strstr(map, "{\"name\": \"Mode\", \"flags\": true, \"members\": ["));
    free(types);
    free(map);
    free(schema);
    sys_remove_tree(project);
}

// `text` with each `from` replaced by `to`. malloc'd.
static char *replaced(const char *text, const char *from, const char *to)
{
    const size_t a = strlen(from), b = strlen(to);
    size_t count = 0;
    for (const char *p = strstr(text, from); p; p = strstr(p + a, from)) count++;
    char *out = malloc(strlen(text) + count * (b + 1) + 1);
    if (!out) abort();
    char *o = out;
    for (const char *p = text;;) {
        const char *at = strstr(p, from);
        if (!at) {
            strcpy(o, p);
            break;
        }
        memcpy(o, p, (size_t)(at - p));
        o += at - p;
        memcpy(o, to, b);
        o += b;
        p = at + a;
    }
    return out;
}

// The members of a Prefab are the project's prefabs and scenes, and those of a ScriptableObject class's data type its
// assets: the C# has their "none" alone, so it is the same whatever the project holds. An enum of the game's own, in C#
// or in Purr, and a data type a `.purr` file declares keep every member; the bake's file has them all.
PURR_TEST(unity_code_names_none_of_the_projects_content)
{
    char project[1024], dir[1024];
    temp_folder(project, sizeof project, "purr_unity_content_test");
    snprintf(dir, sizeof dir, "%s/Packages/dev.purrnet.cheetah.generated", project);
    sys_remove_tree(project);
    PURR_REQUIRE(sys_mkdirs(dir));
    static const char outline[] = "{\"declarations\": [\n"
        "  {\"kind\": \"enum\", \"name\": \"Blueprint\", \"file\": \"" UNITY_CSHARP_FOLDER "Assembly-CSharp.purr\", \"line\": 1, \"column\": 6},\n"
        "  {\"kind\": \"enum\", \"name\": \"Side\", \"file\": \"" UNITY_CSHARP_FOLDER "Assembly-CSharp.purr\", \"line\": 9, \"column\": 6},\n"
        "  {\"kind\": \"enum\", \"name\": \"Weapon\", \"file\": \"Purr/combat.purr\", \"line\": 1, \"column\": 6}\n]}\n";
#define CONTENT_SCHEMA(prefabs, prefab_values, rows, row_values) \
    "{\"abi\":2,\"typesHash\":\"0123456789ABCDEF\",\"game\":\"Content\",\"types\":[],\"enums\":[" \
    "{\"name\":\"Prefab\",\"members\":[\"no prefab\"" prefabs "],\"values\":[0" prefab_values "]}," \
    "{\"name\":\"Blueprint\",\"members\":[\"no Blueprint\"" rows "],\"values\":[0" row_values "]}," \
    "{\"name\":\"Side\",\"members\":[\"Left\",\"Right\"],\"values\":[0,1]}," \
    "{\"name\":\"Weapon\",\"members\":[\"no Weapon\",\"Sword\"],\"values\":[0,1]}]}"
    PURR_REQUIRE(unity_code_write(dir, CONTENT_SCHEMA("", "", "", ""), outline, NULL, 0));
    char *none = read_written(dir, "PurrGame.cs");
    static const char more[] = CONTENT_SCHEMA(",\"UnityEngine.Prefabs.Ball\"", ",1", ",\"Missile\"", ",1");
    PURR_REQUIRE(unity_code_write(dir, more, outline, NULL, 0) && unity_code_components(dir, more, outline, NULL, 0, NULL));
#undef CONTENT_SCHEMA
    char *some = read_written(dir, "PurrGame.cs");
    char *map = read_written(dir, "components.json");
    PURR_CHECK(none && some && strcmp(none, some) == 0);
    PURR_CHECK(some && strstr(some, "public enum Prefab : int") && strstr(some, "public enum Blueprint : int")
               && !strstr(some, "Ball") && !strstr(some, "Missile"));
    PURR_CHECK(some && strstr(some, "        Right = 1,\n") && strstr(some, "        Sword = 1,\n"));
    PURR_CHECK(map && strstr(map, "Ball") && strstr(map, "Missile"));
    free(none);
    free(some);
    free(map);
    sys_remove_tree(project);
}

// A build of the declarations alone, after one that failed, is written into the package only where it declares something
// the C# there hasn't as it is: what only code brings in, Purr's own types and a simulated class's state don't count.
PURR_TEST(unity_code_covers_the_declarations)
{
#define FIELD(name, ref) "{\"name\":\"" name "\",\"type\":\"Side\",\"kind\":\"enum\",\"ref\":" ref ",\"offset\":0,\"size\":4}"
#define TYPE(name, kind, local, fields) "{\"name\":\"" name "\",\"kind\":\"" kind "\",\"local\":" local ",\"fields\":[" fields "]}"
#define SCHEMA(types, sides, scenes, classes) "{\"abi\":1,\"game\":\"Covers\",\"types\":[" types "],\"enums\":[" \
    "{\"name\":\"Side\",\"members\":[" sides "]}],\"scenes\":[" scenes "],\"prefabs\":[],\"identities\":[" classes "]}"
#define TIME TYPE("Time", "singleton", "-1", FIELD("dt", "0"))
#define GUN TYPE("Gun", "component", "-1", FIELD("side", "0"))
#define WALKER TYPE("Walker", "component", "-1", FIELD("speed", "0"))
#define CLASS "{\"name\":\"Walker\",\"class\":\"Walker\"}"
#define SIDES "\"Left\",\"Right\""
    static const char outline[] = "{\"declarations\": [{\"kind\": \"component\", \"name\": \"Gun\", \"file\": \"Gun.purr\"},"
                                  "{\"kind\": \"component\", \"name\": \"Walker\", \"file\": \"" UNITY_CSHARP_FOLDER "Assembly-CSharp.purr\"},"
                                  "{\"kind\": \"event\", \"name\": \"Hit\", \"file\": \"Gun.purr\"}]}";
    // The game's: with a type only its code brings in, and its types numbered otherwise
    static const char was[] = SCHEMA(TYPE("purr_far", "component", "-1", "") "," TIME "," GUN "," WALKER, SIDES, "\"Main\"", CLASS);
    static const struct {
        const char *what, *schema;
        bool covered;
    } cases[] = {
        {"the same, but for what only code brings in", SCHEMA(TIME "," GUN "," WALKER, SIDES, "\"Main\"", CLASS), true},
        {"a type of Purr's own laid out otherwise", SCHEMA(TYPE("Time", "singleton", "-1", "") "," GUN "," WALKER, SIDES, "\"Main\"", CLASS), true},
        {"a field's type numbered otherwise", SCHEMA(TIME "," TYPE("Gun", "component", "-1", FIELD("side", "7")) "," WALKER, SIDES, "\"Main\"", CLASS), true},
        {"a simulated class's state", SCHEMA(TIME "," GUN "," TYPE("Walker", "component", "-1", FIELD("speed", "0") "," FIELD("health", "0")), SIDES, "\"Main\"", CLASS), true},
        {"a component deleted", SCHEMA(TIME "," WALKER, SIDES, "\"Main\"", CLASS), true},
        {"Unity's scene added", SCHEMA(TIME "," GUN "," WALKER, SIDES, "\"Main\",\"UnityEngine.Scenes.Level\"", CLASS), true},
        {"a component more", SCHEMA(TIME "," GUN "," WALKER "," TYPE("Crate", "component", "-1", ""), SIDES, "\"Main\"", CLASS), false},
        {"an event more", SCHEMA(TIME "," GUN "," WALKER "," TYPE("Hit", "event", "-1", ""), SIDES, "\"Main\"", CLASS), false},
        {"a component's field renamed", SCHEMA(TIME "," TYPE("Gun", "component", "-1", FIELD("team", "0")) "," WALKER, SIDES, "\"Main\"", CLASS), false},
        {"a component's field more", SCHEMA(TIME "," TYPE("Gun", "component", "-1", FIELD("side", "0") "," FIELD("team", "0")) "," WALKER, SIDES, "\"Main\"", CLASS), false},
        {"a class's first local field", SCHEMA(TIME "," GUN "," TYPE("Walker", "component", "3", FIELD("speed", "0")) "," TYPE("Walker", "local", "-1", FIELD("seen", "0")), SIDES, "\"Main\"", CLASS), false},
        {"a component made a simulated class", SCHEMA(TIME "," GUN "," WALKER, SIDES, "\"Main\"", CLASS ",{\"name\":\"Gun\",\"class\":\"Gun\"}"), false},
        {"a simulated class made a component", SCHEMA(TIME "," GUN "," WALKER, SIDES, "\"Main\"", ""), false},
        {"an enum's member more", SCHEMA(TIME "," GUN "," WALKER, SIDES ",\"Up\"", "\"Main\"", CLASS), false},
        {"a scene of the game's more", SCHEMA(TIME "," GUN "," WALKER, SIDES, "\"Main\",\"Arena\"", CLASS), false},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        if (unity_code_covers(was, outline, cases[i].schema, outline) == cases[i].covered) continue;
        printf("    %s\n", cases[i].what);
        PURR_CHECK(!"covered as it should be");
    }
    PURR_CHECK(!unity_code_covers(NULL, outline, was, outline));
    PURR_CHECK(!unity_code_covers("not a schema", outline, was, outline));
    PURR_CHECK(!unity_code_covers(was, NULL, was, outline));
    // What the C# has of a declaration that its layout doesn't say, and the functions C# calls
    char *moved = replaced(outline, "\"name\": \"Gun\",", "\"name\": \"Gun\", \"line\": 12, \"column\": 3,");
    char *said = replaced(outline, "\"name\": \"Gun\",", "\"name\": \"Gun\", \"doc\": \"What shoots\",");
    char *called = replaced(outline, "{\"declarations\"", "{\"csharpHelpers\": \"static int Hit();\", \"declarations\"");
    PURR_CHECK(unity_code_covers(was, outline, was, moved));
    PURR_CHECK(!unity_code_covers(was, outline, was, said));
    PURR_CHECK(!unity_code_covers(was, outline, was, called));
    PURR_CHECK(unity_code_covers(was, called, was, called));
    free(moved);
    free(said);
    free(called);
#undef FIELD
#undef TYPE
#undef SCHEMA
#undef TIME
#undef GUN
#undef WALKER
#undef CLASS
#undef SIDES
}

// What a .purr file's commands are in Unity's C# (the outline's csharpCommands): a method of the component whose entity one is
// sent to, or of its namespace's class where no entity is sent it. And its events, which PurrEvents hears (IEvent)
PURR_TEST(unity_code_writes_calls_of_commands)
{
#define VALUE(name, type, kind, dim, ref, offset, size, shape) "{\"name\":\"" name "\",\"type\":\"" type "\",\"kind\":\"" kind "\",\"dim\":" dim ",\"ref\":" ref \
    ",\"offset\":" offset ",\"size\":" size ",\"element\":0,\"shape\":" shape "}"
#define SHAPE(type, kind, dim, size, ref) "{\"type\":\"" type "\",\"kind\":\"" kind "\",\"dim\":" dim ",\"size\":" size ",\"count\":0,\"ref\":" ref ",\"item\":-1,\"value\":-1}"
#define TYPE(name, kind, size, defaults, fields) "{\"name\":\"" name "\",\"kind\":\"" kind "\",\"size\":" size ",\"local\":-1,\"defaults\":\"" defaults "\",\"fields\":[" fields "]}"
    static const char schema[] =
        "{\"abi\":1,\"game\":\"Duel\",\"typesHash\":\"1\",\"types\":["
        TYPE("Duel.Player", "component", "4", "64000000", VALUE("health", "int", "int", "1", "-1", "0", "4", "0")) ","
        TYPE("Duel.Heal", "command", "4", "00000000", VALUE("amount", "int", "int", "1", "-1", "0", "4", "0")) ","
        TYPE("Duel.Push", "command", "36", "000000000000000000000000000000000100000000000040000000000000000000000000",
             VALUE("from", "Entity", "entity", "0", "-1", "0", "16", "1") "," VALUE("side", "Duel.Side", "enum", "0", "0", "16", "4", "2") ","
             VALUE("off", "float3", "float", "3", "-1", "20", "12", "3") "," VALUE("who", "PlayerID", "plain", "0", "-1", "32", "4", "4")) ","
        TYPE("Duel.Reset", "command", "4", "07000000", VALUE("health", "int", "int", "1", "-1", "0", "4", "0")) ","
        TYPE("Duel.health", "command", "1", "00", "") ","
        TYPE("Duel.Restart", "command", "1", "00", "") ","
        TYPE("Quit", "command", "1", "00", "") ","
        TYPE("Duel.Hit", "event", "8", "0000000000000000", VALUE("damage", "int", "int", "1", "-1", "0", "4", "0") "," VALUE("by", "PlayerID", "plain", "0", "-1", "4", "4", "4"))
        "],\"enums\":[{\"name\":\"Duel.Side\",\"size\":4,\"members\":[\"Red\",\"Blue\"],\"values\":[0,1]}],\"scenes\":[],\"prefabs\":[],\"shapes\":["
        SHAPE("int", "int", "1", "4", "-1") "," SHAPE("Entity", "entity", "0", "16", "-1") "," SHAPE("Duel.Side", "enum", "0", "4", "0") ","
        SHAPE("float3", "float", "3", "12", "-1") "," SHAPE("PlayerID", "plain", "0", "4", "-1") "]}";
#undef VALUE
#undef SHAPE
#undef TYPE
    static const char outline[] =
        "{\"declarations\": [\n"
        "  {\"kind\": \"component\", \"name\": \"Duel.Player\", \"file\": \"Duel.purr\", \"line\": 1, \"column\": 1},\n"
        "  {\"kind\": \"command\", \"name\": \"Duel.Heal\", \"file\": \"Duel.purr\", \"line\": 2, \"column\": 1, \"doc\": \"Restores <health>\"},\n"
        "  {\"kind\": \"event\", \"name\": \"Duel.Hit\", \"file\": \"Duel.purr\", \"line\": 3, \"column\": 1}\n"
        "], \"csharpCommands\": [\n"
        "  {\"name\": \"Duel.Heal\", \"called\": \"Heal\", \"on\": \"Duel.Player\", \"needs\": 1},\n"
        "  {\"name\": \"Duel.Push\", \"called\": \"Push\", \"on\": \"Duel.Player\", \"needs\": 1},\n"
        "  {\"name\": \"Duel.Reset\", \"called\": \"Reset\", \"on\": \"Duel.Player\", \"needs\": 0},\n"
        "  {\"name\": \"Duel.health\", \"called\": \"health\", \"on\": \"Duel.Player\", \"needs\": 0},\n"
        "  {\"name\": \"Duel.Restart\", \"called\": \"Restart\", \"space\": \"Duel\", \"needs\": 0},\n"
        "  {\"name\": \"Duel.Sort\", \"called\": \"Sort\", \"space\": \"Duel\", \"says\": \"no \\\"Sort\\\" here\"},\n"
        "  {\"name\": \"Quit\", \"called\": \"Quit\", \"space\": \"\", \"needs\": 0}\n"
        "]}\n";
    char dir[1024];
    temp_folder(dir, sizeof dir, "purr_unity_commands_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    char *player = read_written(dir, "Components/Duel/Player.cs");
    PURR_CHECK(holds(player, "        /// <summary>\n        /// Restores &lt;health&gt;\n        /// <para>Purr's command Duel.Heal, declared in Assets/Duel.purr.</para>\n        /// </summary>\n"
                             "        public void Heal(int amount) => base.PurrSend(\"Duel.Heal\", new object[] { amount });\n"));
    // What a call leaves out: a constant as C#'s own default, and what C# has no constant of by a null in its place
    PURR_CHECK(holds(player, "        public void Push(global::UnityEngine.GameObject from, global::PurrNet.Cheetah.Game.Duel.Side side = (global::PurrNet.Cheetah.Game.Duel.Side)1, "
                             "global::UnityEngine.Vector3? off = null, global::PurrNet.PlayerID who = default) => base.PurrSend(\"Duel.Push\", new object[] { from, side, off ?? "));
    // Unity calls a method Reset itself, in the editor: called the same, it's a property
    PURR_CHECK(holds(player, "        public delegate void Reset_Command(int health = 7);\n"));
    PURR_CHECK(holds(player, "        public Reset_Command Reset => (health) => base.PurrSend(\"Duel.Reset\", new object[] { health });\n"));
    PURR_CHECK(player && !strstr(player, "void Reset("));
    PURR_CHECK(holds(player, "        // Duel.health: C# can't have it on 'Player', which has a 'health' of its own. Rename one of them.\n"));
    PURR_CHECK(player && !strstr(player, "Restart"));
    free(player);
    char *types = read_written(dir, "PurrGame.cs");
    PURR_CHECK(holds(types, "namespace PurrNet.Cheetah.Authoring.Duel\n{\n    public static partial class Duel\n    {\n"));
    PURR_CHECK(holds(types, "        public static void Restart() => global::PurrNet.Cheetah.Commands.Submit(\"Duel.Restart\", null, new object[] { });\n"));
    PURR_CHECK(holds(types, "        [global::System.Obsolete(\"no \\\"Sort\\\" here\", true)] public static object Sort(params object[] given) => default;\n"));
    PURR_CHECK(holds(types, "namespace PurrNet.Cheetah.Authoring\n{\n    public static partial class Functions\n    {\n"));
    PURR_CHECK(holds(types, "    public sealed partial class Hit : global::PurrNet.Cheetah.Unity.PurrEvent, global::PurrNet.Cheetah.IEvent\n"));
    PURR_CHECK(holds(types, "        public global::PurrNet.PlayerID by;\n"));
    free(types);
    // Another command, or one that takes something else, is C# to write again
    char *more = replaced(outline, "\"on\": \"Duel.Player\", \"needs\": 1},\n  {\"name\": \"Duel.Push\"", "\"on\": \"Duel.Player\", \"needs\": 0},\n  {\"name\": \"Duel.Push\"");
    PURR_CHECK(unity_code_covers(schema, outline, schema, outline));
    PURR_CHECK(strcmp(more, outline) != 0 && !unity_code_covers(schema, outline, schema, more));
    free(more);
    sys_remove_tree(dir);
}

// What became of the C# names the last C# had (Library/Purr/renamed.json): a field renamed in its place, a local
// field, a struct renamed (its fields the same), an enum's member, with where each new one is declared; a field
// whose type changed too is removed. Renamed again, the record follows it on; a name back again goes from it. A build
// of the declarations alone records no removals.
PURR_TEST(unity_code_records_what_became_of_names)
{
    char project[1024], dir[1024], record[1024];
    temp_folder(project, sizeof project, "purr_unity_record_test");
    snprintf(dir, sizeof dir, "%s/Packages/dev.purrnet.cheetah.generated", project);
    snprintf(record, sizeof record, "%s/renamed.json", project);
    sys_remove_tree(project);
    PURR_REQUIRE(sys_mkdirs(dir));
    char *v0 = read_written(PURR_UNITY_NAMES, "schema.json");
    PURR_REQUIRE(v0 != NULL);
    char *a = replaced(v0, "{\"name\": \"hp\"", "{\"name\": \"health\"");
    char *b = replaced(a, "\"Trail\"", "\"Streak\"");
    char *c = replaced(b, "\"Angry\"", "\"Shouting\"");
    char *d = replaced(c, "{\"name\": \"heard\"", "{\"name\": \"times\"");
    char *v1 = replaced(d, "{\"name\": \"score\", \"type\": \"int\"", "{\"name\": \"total\", \"type\": \"float\"");
    static const char outline[] =
        "{\"declarations\": [\n"
        "  {\"kind\": \"struct\", \"name\": \"Streak\", \"file\": \"Purr/combat.purr\", \"line\": 2, \"column\": 8},\n"
        "  {\"kind\": \"component\", \"name\": \"Combat.Health\", \"file\": \"Purr/combat.purr\", \"line\": 6, \"column\": 11, \"fields\": "
        "[{\"name\": \"health\", \"type\": \"int\", \"line\": 8}, {\"name\": \"vitality\", \"type\": \"int\", \"line\": 8}, "
        "{\"name\": \"times\", \"type\": \"int\", \"line\": 11, \"local\": true}]},\n"
        "  {\"kind\": \"enum\", \"name\": \"Mode\", \"file\": \"Purr/combat.purr\", \"line\": 16, \"column\": 6}\n"
        "]}\n";
    PURR_REQUIRE(unity_code_record(record, v0, v1, outline, dir, NULL, 0, true));
    char *text = read_written(project, "renamed.json");
    PURR_CHECK(holds(text, "{\"was\": \"Combat.Health.hp\", \"now\": \"Combat.Health.health\", \"file\": \"Assets/Purr/combat.purr\", \"line\": 8}"));
    PURR_CHECK(holds(text, "{\"was\": \"Combat.Health.heard\", \"now\": \"Combat.Health.times\", \"file\": \"Assets/Purr/combat.purr\", \"line\": 11}"));
    PURR_CHECK(holds(text, "{\"was\": \"Trail\", \"now\": \"Streak\", \"file\": \"Assets/Purr/combat.purr\", \"line\": 2}"));
    PURR_CHECK(holds(text, "{\"was\": \"Mode.Angry\", \"now\": \"Mode.Shouting\", \"file\": \"Assets/Purr/combat.purr\", \"line\": 16}"));
    PURR_CHECK(holds(text, "{\"was\": \"Extras.score\", \"removed\": true}"));
    PURR_CHECK(text && !strstr(text, "\"was\": \"Combat.Health\"") && !strstr(text, "armor"));
    free(text);
    // Renamed again: the first rename's new name is the newest
    char *v2 = replaced(v1, "{\"name\": \"health\"", "{\"name\": \"vitality\"");
    PURR_REQUIRE(unity_code_record(record, v1, v2, outline, dir, NULL, 0, true));
    text = read_written(project, "renamed.json");
    PURR_CHECK(holds(text, "{\"was\": \"Combat.Health.hp\", \"now\": \"Combat.Health.vitality\""));
    PURR_CHECK(holds(text, "{\"was\": \"Combat.Health.health\", \"now\": \"Combat.Health.vitality\""));
    free(text);
    // Back to its first name: nothing to explain of it
    PURR_REQUIRE(unity_code_record(record, v2, v0, outline, dir, NULL, 0, true));
    text = read_written(project, "renamed.json");
    PURR_CHECK(text && !strstr(text, "\"was\": \"Combat.Health.hp\"") && !strstr(text, "\"was\": \"Extras.score\""));
    free(text);
    // A build of the declarations alone: no removals
    sys_remove(record);
    PURR_REQUIRE(unity_code_record(record, v0, v1, outline, dir, NULL, 0, false));
    text = read_written(project, "renamed.json");
    PURR_CHECK(text && strstr(text, "Combat.Health.hp") && !strstr(text, "removed"));
    free(text);
    free(a);
    free(b);
    free(c);
    free(d);
    free(v0);
    free(v1);
    free(v2);
    sys_remove_tree(project);
}

static int occurrences(const char *text, const char *part)
{
    int n = 0;
    for (const char *at = text ? strstr(text, part) : NULL; at; at = strstr(at + 1, part)) n++;
    return n;
}

// The Sample's Spark, a component its local entities have (the schema's placement of it, "of" its component): one data
// struct and one class of it, the placement nothing of the package's, and a Put, which a script's PurrEntity.Set writes
// a local entity's Spark with whole; a LocalEntity field (Sparks.first) read and written as its two words. And a
// namespace's folder of components keeps the .meta Unity gave the folder, where a folder with none of the game's
// components left loses its.
PURR_TEST(unity_code_writes_a_local_entitys_component_whole)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_placement_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(path, &size);
    PURR_REQUIRE(schema != NULL);
    PURR_REQUIRE(strstr(schema, "{\"name\":\"Spark\",\"kind\":\"placement\"") != NULL);
    // Spinner in a namespace of its own, whose folder Unity gives a .meta
    char *named = strstr(schema, "{\"name\":\"Spinner\",\"kind\":\"component\"");
    PURR_REQUIRE(named != NULL);
    const size_t at = (size_t)(named - schema) + strlen("{\"name\":\"");
    char *moved = malloc(size + 8);
    PURR_REQUIRE(moved != NULL);
    memcpy(moved, schema, at);
    memcpy(moved + at, "Ns.", 3);
    memcpy(moved + at + 3, schema + at, size - at + 1);
    free(schema);
    static const char outline[] =
        "{\"declarations\": [\n"
        "  {\"kind\": \"component\", \"name\": \"Spark\", \"file\": \"Purr/Bounce.purr\", \"line\": 1, \"column\": 1},\n"
        "  {\"kind\": \"singleton\", \"name\": \"Sparks\", \"local\": true, \"file\": \"Purr/Bounce.purr\", \"line\": 9, \"column\": 1}\n"
        "]}\n";
    PURR_REQUIRE(unity_code_write(dir, moved, outline, NULL, 0));
    snprintf(path, sizeof path, "%s/PurrGameData.cs", dir);
    char *data = sys_read_file(path, &size);
    PURR_REQUIRE(data != NULL);
    PURR_CHECK(occurrences(data, "public partial struct Spark : global::PurrNet.Cheetah.IComponent") == 1);
    PURR_CHECK(strstr(data, "Put") && strstr(data, "(in global::PurrNet.Cheetah.Game.Spark value, byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)"));
    PURR_CHECK(strstr(data, "into.first = new global::PurrNet.Cheetah.LocalEntity(v->first.birth, v->first.lineage);") != NULL);
    PURR_CHECK(strstr(data, "*(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 0) = new global::PurrNet.Cheetah.Unity.PurrLocalEntityId { birth = "
                            "value.first.birth, lineage = value.first.lineage };") != NULL);
    free(data);
    snprintf(path, sizeof path, "%s/PurrGame.cs", dir);
    char *types = sys_read_file(path, &size);
    PURR_REQUIRE(types != NULL);
    PURR_CHECK(strstr(types, "PurrTypes.DataWrites<global::PurrNet.Cheetah.Game.Spark>(global::PurrNet.Cheetah.Authoring.PurrGameData.Put") != NULL);
    PURR_CHECK(!strstr(types, "placement") && !strstr(types, "Spark_"));
    PURR_CHECK(occurrences(types, "partial struct Transform") == 1); // Transform's placement isn't a second
    PURR_CHECK(!strstr(types, "partial struct Sparks")); // A local singleton's Unity side is a component (below)
    free(types);
    PURR_REQUIRE(unity_code_components(dir, moved, outline, NULL, 0, NULL));
    snprintf(path, sizeof path, "%s/components.json", dir);
    char *map = sys_read_file(path, &size);
    PURR_REQUIRE(map != NULL);
    PURR_CHECK(!strstr(map, "Sparks")); // Not authored in a PurrEntity
    free(map);
    // Sparks' LocalEntity is the local world's handle in its layout, which finds the GameObject showing a local entity
    snprintf(path, sizeof path, "%s/Components/Sparks.cs", dir);
    char *sparks = sys_read_file(path, &size);
    PURR_REQUIRE(sparks != NULL);
    PURR_CHECK(strstr(sparks, "public sealed partial class Sparks : global::PurrNet.Cheetah.Unity.PurrSingletonComponent") != NULL);
    PURR_CHECK(strstr(sparks, "[global::System.Runtime.InteropServices.FieldOffset(0)] public global::PurrNet.Cheetah.Unity.PurrLocalEntityId first;") != NULL);
    PURR_CHECK(strstr(sparks, "first = runner.GameObjectOf(v.first);") != NULL);
    PURR_CHECK(strstr(sparks, "if (this.first != null) *(global::PurrNet.Cheetah.Unity.PurrLocalEntityId*)(into + 0) = writer.LocalEntity(this.first);") != NULL);
    free(sparks);
    // The folders' metas: Ns holds Spinner, Gone holds nothing of the game's
    snprintf(path, sizeof path, "%s/Components/Ns/Spinner.cs", dir);
    PURR_REQUIRE(sys_exists(path));
    char ns_meta[1024], gone_meta[1024];
    snprintf(ns_meta, sizeof ns_meta, "%s/Components/Ns.meta", dir);
    snprintf(gone_meta, sizeof gone_meta, "%s/Components/Gone.meta", dir);
    PURR_REQUIRE(sys_write_text(ns_meta, "fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\n"));
    PURR_REQUIRE(sys_write_text(gone_meta, "fileFormatVersion: 2\nguid: fedcba9876543210fedcba9876543210\n"));
    PURR_REQUIRE(unity_code_write(dir, moved, outline, NULL, 0));
    PURR_CHECK(sys_exists(ns_meta));
    PURR_CHECK(!sys_exists(gone_meta));
    free(moved);
    sys_remove_tree(dir);
}

// The Sample's Tuning, a local singleton: its Unity side is a component of its own (Components/Tuning.cs, its GUID its
// name's), which a scene holds with no code: its fields as a component's, their declared defaults (the schema's for a
// local singleton), what Unity can't author (an int4) left out;
// WriteValue puts each authored field into its layout (a struct in place, by its PutLocal), ReadLive shows the live
// values. PurrGame.cs has no struct of it, and components.json no entry: no entity has it.
PURR_TEST(unity_code_writes_a_local_singletons_component)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_singleton_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(path, &size);
    PURR_REQUIRE(schema != NULL);
    PURR_REQUIRE(strstr(schema, "{\"name\":\"Tuning\",\"kind\":\"struct\",\"size\":136,\"local\":-1,\"defaults\":\"") != NULL);
    char *outline = sys_read_file(PURR_UNITY_SAMPLE_OUTLINE, &size);
    PURR_REQUIRE(outline != NULL);
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0));
    snprintf(path, sizeof path, "%s/Components/Tuning.cs", dir);
    char *tuning = sys_read_file(path, &size);
    PURR_REQUIRE(tuning != NULL);
    PURR_CHECK(strstr(tuning, "[global::UnityEngine.AddComponentMenu(\"PurrNet Cheetah/Tuning\")]") != NULL);
    PURR_CHECK(strstr(tuning, "public sealed partial class Tuning : global::PurrNet.Cheetah.Unity.PurrSingletonComponent") != NULL);
    PURR_CHECK(strstr(tuning, "public float speed = 2f;") && strstr(tuning, "public string greeting = \"hi\";"));
    PURR_CHECK(strstr(tuning, "public global::UnityEngine.Color tint = new global::UnityEngine.Color(1f, 1f, 1f, 1f);") != NULL);
    PURR_CHECK(!strstr(tuning, " kept;") && !strstr(tuning, "kept ="));
    PURR_CHECK(strstr(tuning, "*(float*)(into + 0) = this.speed;") != NULL);
    PURR_CHECK(strstr(tuning, "*(global::PurrNet.Cheetah.Unity.PurrText*)(into + 8) = writer.Text(this.greeting);") != NULL);
    PURR_CHECK(strstr(tuning, "*(global::PurrNet.Cheetah.Unity.PurrList*)(into + 16) = writer.List(this.steps);") != NULL);
    PURR_CHECK(strstr(tuning, "pin.PutLocal((into + 40), writer);") != NULL);
    PURR_CHECK(!strstr(tuning, "UnityEngine.Texture") && !strstr(tuning, "assets.Texture"));
    PURR_CHECK(strstr(tuning, "this.speed = v.speed;") && strstr(tuning, "this.greeting = v.greeting.Read(packet, this.greeting);"));
    PURR_CHECK(strstr(tuning, "protected override uint ValueSize => 136u;") != NULL);
    free(tuning);
    char guid[33], meta[128];
    unity_code_guid("Tuning", guid);
    snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    snprintf(path, sizeof path, "%s/Components/Tuning.cs.meta", dir);
    char *written = sys_read_file(path, &size);
    PURR_CHECK(written && strcmp(written, meta) == 0);
    free(written);
    snprintf(path, sizeof path, "%s/PurrGame.cs", dir);
    char *types = sys_read_file(path, &size);
    PURR_REQUIRE(types != NULL);
    PURR_CHECK(!strstr(types, "partial struct Tuning") && !strstr(types, "partial struct Notes"));
    PURR_CHECK(strstr(types, "public unsafe void PutLocal(byte* into, global::PurrNet.Cheetah.Unity.PurrLocalWriter writer)") != NULL); // Pin's
    free(types);
    PURR_REQUIRE(unity_code_components(dir, schema, outline, NULL, 0, NULL));
    snprintf(path, sizeof path, "%s/components.json", dir);
    char *map = sys_read_file(path, &size);
    PURR_CHECK(map && !strstr(map, "\"Tuning\""));
    free(map);
    free(outline);
    free(schema);
    sys_remove_tree(dir);
}

// Two components whose names differ only in case: one script for both where the system's files have no case, so that
// the C# would name a class no file has. There it's an error that names them, before a file is written. Elsewhere each
// has its own.
PURR_TEST(unity_code_keeps_components_apart_that_differ_in_case)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_case_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    char *sample = sys_read_file(path, NULL);
    PURR_REQUIRE(sample != NULL);
    char *schema = replaced(sample, "\"name\":\"Spinner\"", "\"name\":\"BALL\"");
    PURR_REQUIRE(strcmp(schema, sample) != 0);
    free(sample);
    PURR_REQUIRE(sys_write_text(strcat(strcpy(path, dir), "/case"), "") && sys_remove_tree(strcat(strcpy(path, dir), "/Components")));
    const bool one_file = exists_written(dir, "CASE");
    const bool written = unity_code_write(dir, schema, NULL, NULL, 0);
    PURR_CHECK(written == !one_file);
    PURR_CHECK(exists_written(dir, "PurrGame.cs") == !one_file);
    PURR_CHECK(exists_written(dir, "Components/Ball.cs") == !one_file && exists_written(dir, "Components/BALL.cs") == !one_file);
    free(schema);
    sys_remove_tree(dir);
}

PURR_TEST(unity_code_guid_is_the_names)
{
    char a[33], b[33];
    unity_code_guid("Ball", a);
    unity_code_guid("Ball", b);
    PURR_CHECK(strcmp(a, b) == 0 && strlen(a) == 32);
    PURR_CHECK(strcmp(a, "18e91fa09cbe771fd854a850aca40821") == 0); // The Sample's Ball, which its prefabs name
    unity_code_guid("Spinner", b);
    PURR_CHECK(strcmp(a, b) != 0);
}

// The C# comes with no components.json, which is no file of source control's, and components.json with no C#; what it
// says it was written of, and its scripts, read back; and one that says nothing, isn't there or doesn't read is of
// nothing.
PURR_TEST(unity_code_components_alone)
{
    char dir[1024], alone[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_components_test");
    snprintf(alone, sizeof alone, "%s/alone", dir);
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(alone));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    char *schema = sys_read_file(path, NULL);
    PURR_REQUIRE(schema != NULL);
    PURR_REQUIRE(unity_code_write(dir, schema, NULL, NULL, 0));
    PURR_REQUIRE(unity_code_components(alone, schema, NULL, NULL, 0, "0123456789abcdef"));
    snprintf(path, sizeof path, "%s/components.json", dir);
    PURR_CHECK(!sys_exists(path));
    char *map = read_written(alone, "components.json");
    PURR_REQUIRE(map != NULL);
    PURR_CHECK(strstr(map, "\", \"declared\": \"0123456789abcdef\", \"components\": [") != NULL);
    snprintf(path, sizeof path, "%s/PurrGame.cs", alone);
    PURR_CHECK(!sys_exists(path));
    snprintf(path, sizeof path, "%s/Components", alone);
    PURR_CHECK(!sys_exists(path));

    snprintf(path, sizeof path, "%s/components.json", alone);
    unity_components found = unity_code_read_components(path);
    char ball[33];
    unity_code_guid("Ball", ball);
    bool there = false;
    for (int i = 0; i < found.count; i++) there = there || strcmp(found.guids[i], ball) == 0;
    PURR_CHECK(strcmp(found.of, "0123456789abcdef") == 0 && there);
    free(found.guids);
    const size_t size = strlen(map) + 64;
    char *marked = malloc(size);
    PURR_REQUIRE(marked != NULL);
    snprintf(marked, size, "<<<<<<< HEAD\n%s", map);
    PURR_REQUIRE(sys_write_text(path, marked));
    found = unity_code_read_components(path);
    PURR_CHECK(!found.of[0] && !found.count && !found.guids);
    free(marked);
    PURR_REQUIRE(unity_code_components(alone, schema, NULL, NULL, 0, NULL)); // As purr wrote it before
    found = unity_code_read_components(path);
    PURR_CHECK(!found.of[0] && found.count > 0);
    free(found.guids);
    PURR_REQUIRE(sys_remove(path));
    found = unity_code_read_components(path);
    PURR_CHECK(!found.of[0] && !found.count);
    free(map);
    free(schema);
    sys_remove_tree(dir);
}

// A simulated class of the game's C# (the schema's "identities" names its component, as purr unity's build adds them):
// the game's class is the script Unity's objects hold, so the package has no component script of it (the one written
// when it was a component of the C#'s is removed), no entry in components.json, which the converter would bake a
// second component from, and no class registered for it. Another component keeps all three.
PURR_TEST(unity_code_writes_no_script_of_a_simulated_class)
{
    char dir[1024], path[1024];
    temp_folder(dir, sizeof dir, "purr_unity_identity_test");
    sys_remove_tree(dir);
    PURR_REQUIRE(sys_mkdirs(dir));
    snprintf(path, sizeof path, "%s/schema.json", PURR_UNITY_SAMPLE_RECORDS);
    size_t size = 0;
    char *schema = sys_read_file(path, &size);
    PURR_REQUIRE(schema != NULL && size > 0 && schema[size - 1] == '}');
    static const char outline[] =
        "{\"declarations\": [\n"
        "  {\"kind\": \"component\", \"name\": \"Spinner\", \"file\": \"Library/Purr/csharp/Game.purr\", \"line\": 1, \"column\": 1},\n"
        "  {\"kind\": \"component\", \"name\": \"Ball\", \"file\": \"Purr/Bounce.purr\", \"line\": 9, \"column\": 1}\n"
        "]}\n";
    PURR_REQUIRE(unity_code_write(dir, schema, outline, NULL, 0) && unity_code_components(dir, schema, outline, NULL, 0, NULL));
    snprintf(path, sizeof path, "%s/Components/Spinner.cs", dir);
    PURR_CHECK(sys_exists(path));
    char *map = read_written(dir, "components.json");
    PURR_CHECK(map && strstr(map, "{\"name\": \"Spinner\", "));
    free(map);

    static const char identities[] = ",\"identities\":[{\"name\":\"Spinner\",\"class\":\"Game.Spinner\",\"assembly\":\"Game\","
                                     "\"commands\":[]}]}";
    char *named = malloc(size + sizeof identities);
    PURR_REQUIRE(named != NULL);
    memcpy(named, schema, size - 1);
    memcpy(named + size - 1, identities, sizeof identities);
    free(schema);
    PURR_REQUIRE(unity_code_write(dir, named, outline, NULL, 0) && unity_code_components(dir, named, outline, NULL, 0, NULL));
    free(named);
    snprintf(path, sizeof path, "%s/Components/Spinner.cs", dir);
    PURR_CHECK(!sys_exists(path));
    snprintf(path, sizeof path, "%s/Components/Spinner.cs.meta", dir);
    PURR_CHECK(!sys_exists(path));
    snprintf(path, sizeof path, "%s/Components/Ball.cs", dir);
    PURR_CHECK(sys_exists(path));
    map = read_written(dir, "components.json");
    PURR_CHECK(map && !strstr(map, "\"Spinner\"") && strstr(map, "{\"name\": \"Ball\", "));
    free(map);
    char *types = read_written(dir, "PurrGame.cs");
    // The types' hash is no const: one is in the assembly's public face, and every script of the project that sees the
    // assembly would compile again for each new field of state
    PURR_CHECK(types && strstr(types, "public static string Hash => \"") && !strstr(types, "const string Hash"));
    PURR_CHECK(types && !strstr(types, "PurrNet.Cheetah.Authoring.Spinner") && strstr(types, "\"Ball\", typeof(global::PurrNet.Cheetah.Authoring.Ball)"));
    free(types);
    sys_remove_tree(dir);
}
