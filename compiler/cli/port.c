// `purr port`: a Unity project's MonoBehaviours made simulated, each change shown before anything is written.
// The porter is C# (compiler/csharp/Porter), a program the Unity package ships
// beside its analyzer (Editor/Porter~/purr-port.dll, compiler/csharp/PortTool). This finds the project the scripts
// are in, and in what Unity last compiled it with (Library/Bee's build graph, or Library/MSBuild's project data from
// Unity 7) the .NET Unity's compiler runs on and the package the project has, and runs the porter there with the
// arguments as they were given. purr brings no .NET of its own and needs none installed: a project Unity has compiled
// has both, and the porter that runs is the project's own package's, of the same lowering as the analyzer that compiles
// its scripts. A web game's TypeScript has a porter of its own (port_web.c).

#include "port.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "json.h"
#include "port_web.h"
#include "say.h"
#include "sys.h"

#ifdef _WIN32
#define DOTNET "dotnet.exe"
#else
#define DOTNET "dotnet"
#endif

static const char usage[] =
    "usage: purr port [--write] [--json] <script or folder>...\n"
    "       purr port --apply <file purr port --json wrote> [--json]\n";

// The package's analyzer, as a compile names it: the package is the folder above
static const char analyzer_tail[] = "/Runtime/Api/Analyzer/PurrNet.Cheetah.CSharp.Analyzer.dll";

static char *copy(const char *s, size_t n)
{
    char *c = malloc(n + 1);
    if (!c) abort();
    memcpy(c, s, n);
    c[n] = '\0';
    return c;
}

static void forward_slashes(char *s)
{
    for (; *s; s++)
        if (*s == '\\') *s = '/';
}

// The folder `path` (absolute) is in, or it, with both Assets and ProjectSettings in it; NULL for none. malloc'd.
static char *project_above(const char *path)
{
    char *at = copy(path, strlen(path));
    for (;;) {
        char *assets = path_join(at, "Assets"), *settings = path_join(at, "ProjectSettings");
        const bool found = sys_is_dir(assets) && sys_is_dir(settings);
        free(assets);
        free(settings);
        if (found) return at;
        char *up = path_dir(at);
        if (!up || !*up || strlen(up) >= strlen(at)) {
            free(up);
            free(at);
            return NULL;
        }
        free(at);
        at = up;
    }
}

// What runs the porter: the program Unity's compile ran its compiler with (its .NET; NULL where none is named), and
// the package whose analyzer that compile was given
typedef struct found {
    char *dotnet, *package;
} found;

// What a build system's record is
typedef enum outcome {
    NOT_THE_EDITORS,
    UNREADABLE,
    WITHOUT_PACKAGE,
    FOUND,
} outcome;

// The symbol every compile of the editor's has, and no player's
static const char editor_define[] = "UNITY_EDITOR";

// The value of a response file's line `-name:value` or `/name:value`, its quotes taken off; NULL for another name
static char *option(const char *line, const char *name)
{
    if (line[0] != '-' && line[0] != '/') return NULL;
    const size_t n = strlen(name);
    if (strncmp(line + 1, name, n) != 0 || line[1 + n] != ':') return NULL;
    const char *value = line + 2 + n;
    size_t len = strcspn(value, "\r\n");
    if (len >= 2 && value[0] == '"' && value[len - 1] == '"') {
        value++;
        len -= 2;
    }
    return copy(value, len);
}

// The package's folder, where `analyzer` is the package's; NULL for another
static char *package_of(const char *project, const char *analyzer)
{
    char *path = copy(analyzer, strlen(analyzer)), *package = NULL;
    forward_slashes(path);
    const size_t n = strlen(path), tail = sizeof analyzer_tail - 1;
    if (n > tail && strcmp(path + n - tail, analyzer_tail) == 0) {
        path[n - tail] = '\0';
        const bool whole = path[0] == '/' || (path[0] && path[1] == ':');
        package = whole ? copy(path, strlen(path)) : path_join(project, path);
    }
    free(path);
    return package;
}

// Whether a list of symbols (`A;B`) has the editor's
static bool defines_editor(const char *symbols)
{
    static const char separators[] = ";, ";
    for (const char *at = symbols; *at; at += strspn(at, separators)) {
        const size_t n = strcspn(at, separators);
        if (n == sizeof editor_define - 1 && strncmp(at, editor_define, n) == 0) return true;
        at += n;
    }
    return false;
}

// What a compile's response files say of it: whether it is the editor's, and the package's folder where it was given
// the package's analyzer
typedef struct compile {
    bool editors;
    char *package;
} compile;

// Added to what `out` has. False where it can't be read.
static bool read_response(const char *project, const char *response, compile *out)
{
    size_t size = 0;
    char *text = sys_read_file(response, &size);
    if (!text) return false;
    for (char *line = text; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        while (*line == ' ' || *line == '\t') line++;
        char *symbols = option(line, "define");
        if (!symbols) symbols = option(line, "d");
        if (symbols) out->editors = out->editors || defines_editor(symbols);
        free(symbols);
        char *analyzer = option(line, "analyzer");
        if (!analyzer) analyzer = option(line, "a");
        if (analyzer && !out->package) out->package = package_of(project, analyzer);
        free(analyzer);
    }
    free(text);
    return true;
}

// The compile an action runs, of every response file it names (`"@X.rsp" "@X.rsp2"`), as csc reads them. One whose
// first is gone is an older build's.
static outcome read_compile(const char *project, const char *action, char **package)
{
    static const char named[] = "\"@";
    compile read = {0};
    outcome is = NOT_THE_EDITORS;
    bool first = true;
    for (const char *at = strstr(action, named); at; at = strstr(at, named), first = false) {
        at += sizeof named - 1;
        const char *end = strchr(at, '"');
        if (!end) break;
        char *path = copy(at, (size_t)(end - at));
        const bool whole = path[0] == '/' || path[0] == '\\' || (path[0] && path[1] == ':');
        char *response = whole ? copy(path, strlen(path)) : path_join(project, path);
        free(path);
        const bool there = sys_exists(response);
        if (there && !read_response(project, response, &read)) is = UNREADABLE;
        free(response);
        if (is == UNREADABLE || (first && !there)) break;
        at = end + 1;
    }
    if (is != UNREADABLE && read.editors) is = read.package ? FOUND : WITHOUT_PACKAGE;
    if (is == FOUND) *package = read.package;
    else free(read.package);
    return is;
}

// The program an action runs: its first word, quoted where its path has spaces
static char *program_of(const char *action)
{
    while (*action == ' ') action++;
    if (action[0] != '"') return copy(action, strcspn(action, " "));
    return copy(action + 1, strcspn(action + 1, "\""));
}

// In a build graph of Bee's: the first of the editor's compiles whose response file has the package's analyzer
static outcome find_in_graph(const char *project, const json *graph, found *out)
{
    const json *nodes = json_get(graph, "Nodes");
    outcome is = NOT_THE_EDITORS;
    for (int i = 0; nodes && nodes->kind == JSON_ARRAY && i < nodes->count; i++) {
        const char *annotation = json_str(json_get(nodes->items[i], "Annotation"));
        const char *action = json_str(json_get(nodes->items[i], "Action"));
        if (!annotation || !action || strncmp(annotation, "Csc ", 4) != 0) continue;
        const outcome of = read_compile(project, action, &out->package);
        if (of == NOT_THE_EDITORS) continue;
        is = of;
        if (of == WITHOUT_PACKAGE) continue;
        if (of == FOUND) out->dotnet = program_of(action);
        break;
    }
    return is;
}

// Reads a file of `project`'s that holds JSON; NULL where it can't. json_release frees it.
static const json *read_json(const char *path)
{
    size_t size = 0;
    char *text = sys_read_file(path, &size);
    const json *read = text ? json_parse(text, size) : NULL;
    free(text);
    return read;
}

// The .NET in the editor whose Data folder MSBuild's files name, or the one its script updater is given where that
// folder has none; NULL where they name none
static char *editor_dotnet(const char *project)
{
    size_t size = 0;
    char *location = path_join(project, "Library/MSBuild/unitylocation.txt");
    char *data = sys_read_file(location, &size);
    free(location);
    char *dotnet = NULL;
    if (data) {
        data[strcspn(data, "\r\n")] = '\0';
        dotnet = path_join(data, "DotNetSdk/" DOTNET);
        free(data);
        if (sys_exists(dotnet)) return dotnet;
    }
    char *updater = path_join(project, "Library/MSBuild/ScriptUpdater/unity.scriptupdater.json");
    const char *named = json_str(json_get(read_json(updater), "dotnetPath"));
    free(updater);
    if (!named) return dotnet;
    free(dotnet);
    return copy(named, strlen(named));
}

static bool is_editors(const json *assembly)
{
    const json *defines = json_get(assembly, "defines");
    for (int i = 0; defines && defines->kind == JSON_ARRAY && i < defines->count; i++) {
        const char *symbol = json_str(defines->items[i]);
        if (symbol && strcmp(symbol, editor_define) == 0) return true;
    }
    return false;
}

// In MSBuild's project data: the first of the editor's assemblies compiled with the package's analyzer
static outcome find_in_project_data(const char *project, const json *data, found *out)
{
    const json *assemblies = json_get(data, "projects");
    outcome is = NOT_THE_EDITORS;
    for (int i = 0; assemblies && assemblies->kind == JSON_ARRAY && i < assemblies->count; i++) {
        if (!is_editors(assemblies->items[i])) continue;
        is = WITHOUT_PACKAGE;
        const json *analyzers = json_get(assemblies->items[i], "analyzerPaths");
        for (int k = 0; analyzers && analyzers->kind == JSON_ARRAY && k < analyzers->count; k++) {
            const char *analyzer = json_str(analyzers->items[k]);
            if (analyzer) out->package = package_of(project, analyzer);
            if (!out->package) continue;
            out->dotnet = editor_dotnet(project);
            return FOUND;
        }
    }
    return is;
}

// Where each of Unity's build systems records its compiles, and what reads such a record
typedef struct build_system {
    const char *folder, *prefix, *suffix;
    outcome (*find)(const char *project, const json *record, found *out);
} build_system;

static const build_system build_systems[] = {
    {"Library/Bee", "", ".dag.json", find_in_graph},
    {"Library/MSBuild/ProjectData", "Editor", ".json", find_in_project_data},
};

typedef struct record {
    char *path;
    uint64_t written;
    const build_system *system;
} record;

typedef struct records {
    record *items;
    int count, capacity;
    const char *folder; // Being listed, of `system`
    const build_system *system;
} records;

static void add_record(void *user, const char *name, const bool is_dir)
{
    records *r = user;
    const size_t n = strlen(name), prefix = strlen(r->system->prefix), suffix = strlen(r->system->suffix);
    if (is_dir || n < prefix + suffix || strncmp(name, r->system->prefix, prefix) != 0 || strcmp(name + n - suffix, r->system->suffix) != 0) return;
    if (r->count == r->capacity) {
        r->capacity = r->capacity ? r->capacity * 2 : 8;
        r->items = realloc(r->items, sizeof *r->items * (size_t)r->capacity);
        if (!r->items) abort();
    }
    char *path = path_join(r->folder, name);
    r->items[r->count++] = (record){path, sys_file_written(path), r->system};
}

static int newest_first(const void *a, const void *b)
{
    const uint64_t x = ((const record *)a)->written, y = ((const record *)b)->written;
    return (x < y) - (x > y);
}

static outcome find_in(const char *project, const record *from, found *out)
{
    const json *read = read_json(from->path);
    const outcome is = read ? from->system->find(project, read, out) : UNREADABLE;
    json_release();
    return is;
}

static void explain(const char *project, const outcome is, const char *record)
{
    switch (is) {
    case NOT_THE_EDITORS:
        say_error("port needs Unity's last compile (Library/Bee or Library/MSBuild), and %s has none. Open the "
                  "project in Unity once, then run port again", project);
        break;
    case UNREADABLE:
        say_error("port can't read Unity's last compile (%s). Unity may be writing it. Try again in a moment, or "
                  "let Unity compile the project again", record);
        break;
    case WITHOUT_PACKAGE:
        say_error("%s was last compiled without the dev.purrnet.cheetah package. Add it, let Unity "
                  "compile, then run port again", project);
        break;
    case FOUND:
        break;
    }
}

// The newest record of the editor's compiles, as the porter finds it (EditorBuild.cs): Unity writes one for the editor
// and one for each player, and a project moved to another Unity can have both build systems'
static int find_runner(const char *project, found *out)
{
    records r = {0};
    for (size_t i = 0; i < sizeof build_systems / sizeof *build_systems; i++) {
        char *folder = path_join(project, build_systems[i].folder);
        r.folder = folder;
        r.system = &build_systems[i];
        sys_list(folder, add_record, &r);
        free(folder);
    }
    if (r.count) qsort(r.items, (size_t)r.count, sizeof *r.items, newest_first);
    outcome is = NOT_THE_EDITORS;
    int at = 0;
    while (at < r.count && (is = find_in(project, &r.items[at], out)) == NOT_THE_EDITORS) at++;
    explain(project, is, at < r.count ? r.items[at].path : NULL);
    for (int i = 0; i < r.count; i++) free(r.items[i].path);
    free(r.items);
    return is == FOUND ? 0 : 1;
}

int purr_port(const int argc, char **argv)
{
    // The arguments go to the porter as they are; the project is the one the first script, folder or shown file is in
    const char *first = NULL, *project_named = NULL;
    bool apply = false;
    for (int i = 2; i < argc; i++) {
        const char *arg = argv[i];
        if (strcmp(arg, "--apply") == 0 || strcmp(arg, "--project") == 0 || strcmp(arg, "--roslyn") == 0) {
            if (i + 1 >= argc) {
                say_error("port's %s needs a path\n%s", arg, usage);
                return 2;
            }
            if (strcmp(arg, "--apply") == 0) {
                apply = true;
                if (!first) first = argv[i + 1];
            }
            if (strcmp(arg, "--project") == 0) project_named = argv[i + 1];
            i++;
        } else if (strcmp(arg, "--write") == 0 || strcmp(arg, "--json") == 0) {
        } else if (arg[0] == '-') {
            say_error("port doesn't take '%s'\n%s", arg, usage);
            return 2;
        } else if (!first) {
            first = arg;
        }
    }
    if (!first) {
        say_error("port needs scripts or folders to convert, like `purr port Assets/Scripts/Player.cs` or `purr port src/player.ts`\n%s", usage);
        return 2;
    }
    char *named = path_absolute(project_named ? project_named : first), *unity = project_above(named);
    char *web = port_web_project(project_named ? project_named : first, apply && !project_named, unity != NULL);
    free(unity);
    free(named);
    if (web) {
        const int code = port_web(web, argc, argv);
        free(web);
        return code;
    }
    if (port_is_typescript(first)) {
        say_error("%s isn't in a TypeScript project (a folder with a tsconfig.json)", first);
        return 1;
    }
    char *project = NULL;
    if (project_named) {
        project = path_absolute(project_named);
    } else {
        char *at = path_absolute(first);
        project = project_above(at);
        free(at);
        // A shown file kept outside the project: the project of the folder purr runs in
        if (!project && apply) {
            char *here = path_absolute(".");
            project = project_above(here);
            free(here);
        }
    }
    if (!project) {
        say_error("%s isn't in a Unity project (a folder with Assets and ProjectSettings) or a web one (a folder with a tsconfig.json)", first);
        return 1;
    }
    const size_t length = strlen(project);
    if (length > 1 && project[length - 1] == '/') project[length - 1] = '\0';
    found runner = {0};
    if (find_runner(project, &runner) != 0) {
        free(project);
        return 1;
    }
    char *porter = path_join(runner.package, "Editor/Porter~/purr-port.dll");
    int code = 1;
    if (!sys_exists(porter)) {
        say_error("the project's dev.purrnet.cheetah package (%s) has no Editor/Porter~/purr-port.dll. "
                  "Update the package", runner.package);
    } else if (!runner.dotnet || !sys_exists(runner.dotnet)) {
        say_error("the .NET that Unity last compiled %s with is missing (%s). Open the project in Unity once, then run port again",
                project, runner.dotnet ? runner.dotnet : "Library/MSBuild names none");
    } else {
        const char **args = malloc(sizeof *args * (size_t)(argc + 6));
        if (!args) abort();
        int n = 0;
        args[n++] = runner.dotnet;
        args[n++] = "exec";
        args[n++] = porter;
        if (!project_named) {
            args[n++] = "--project";
            args[n++] = project;
        }
        for (int i = 2; i < argc; i++) args[n++] = argv[i];
        args[n] = NULL;
        code = sys_run(args, NULL, false);
        if (code < 0) {
            say_error("couldn't start the porter with Unity's .NET (%s)", runner.dotnet);
            code = 1;
        }
        free(args);
    }
    free(porter);
    free(runner.dotnet);
    free(runner.package);
    free(project);
    return code;
}
