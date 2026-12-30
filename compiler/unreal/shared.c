#include "shared.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../cli/build.h"
#include "../cli/stage.h"
#include "../cli/sys.h"
#include "say.h"
#include "../src/common.h"
#include "../src/unreal_api.h"

typedef struct header {
    const char *name; // Combat
    const char *path;
    const char *text, *end; // In what purr_unreal_headers gave
} header;

typedef struct place { // A folder being listed, and what is found under it
    const char *folder;
    const char *ends;
    VEC(const char *) files;
} place;

static bool ends(const char *name, const char *with)
{
    const size_t n = strlen(name), w = strlen(with);
    return n > w && strcmp(name + n - w, with) == 0;
}

static void look(void *user, const char *name, const bool is_dir)
{
    place *in = user;
    if (!is_dir && !ends(name, in->ends)) return;
    char *path = path_join(in->folder, name);
    if (!is_dir) {
        vec_push(in->files, (const char *)path);
        return;
    }
    const char *had = in->folder;
    in->folder = path;
    sys_list(path, look, in);
    in->folder = had;
    free(path);
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static place under(const char *folder, const char *with)
{
    place in = {.folder = folder, .ends = with};
    if (sys_is_dir(folder)) sys_list(folder, look, &in);
    if (in.files.count) qsort(in.files.items, (size_t)in.files.count, sizeof *in.files.items, by_name);
    return in;
}

static const char *joined(const char *a, const char *b, const char *c)
{
    sb text = {0};
    sb_printf(&text, "%s%s%s", a, b, c);
    for (char *p = text.data; *p; p++)
        if (*p == '\\') *p = '/';
    return text.data;
}

// The folder `path` is in, "" at the top
static const char *folder_of(const char *path)
{
    const char *cut = strrchr(path, '/');
    return cut ? str_to_cstr((str){path, (int)(cut - path)}) : "";
}

// The .Build.cs of the module `path`, a file of the project's, is in. NULL for none
static const char *module_of(const place *modules, const char *path)
{
    for (const char *at = folder_of(path); *at; at = folder_of(at))
        for (int i = 0; i < modules->files.count; i++)
            if (strcmp(folder_of(modules->files.items[i]), at) == 0) return modules->files.items[i];
    return NULL;
}

// Where the headers of packages go: the module of the project's own name, else its first
static const char *main_module(const place *modules, const char *project)
{
    const place names = under(project, ".uproject");
    for (int n = 0; n < names.files.count; n++) {
        if (strcmp(folder_of(names.files.items[n]), project) != 0) continue;
        const char *base = strrchr(names.files.items[n], '/') + 1;
        const char *own = joined("/", str_to_cstr((str){base, (int)(strlen(base) - strlen(".uproject"))}), ".Build.cs");
        for (int i = 0; i < modules->files.count; i++)
            if (ends(modules->files.items[i], own)) return modules->files.items[i];
    }
    return modules->files.count ? modules->files.items[0] : NULL;
}

// "MYGAME_API", of `<folder>/MyGame.Build.cs`
static const char *macro_of(const char *module)
{
    const char *base = strrchr(module, '/') + 1;
    char *name = str_to_cstr((str){base, (int)(strlen(base) - strlen(".Build.cs"))});
    for (char *p = name; *p; p++) *p = (char)toupper((unsigned char)*p);
    return joined(name, "_API", "");
}

// `to`, a folder, from the folder `from`, both of one project: "../Rules/", or "" for the same
static const char *from_to(const char *from, const char *to)
{
    size_t same = 0;
    for (size_t i = 0;; i++) {
        const bool from_ends = !from[i] || from[i] == '/', to_ends = !to[i] || to[i] == '/';
        if (from_ends && to_ends) same = i;
        if (!from[i] || !to[i] || from[i] != to[i]) break;
    }
    sb path = {0};
    for (const char *p = from + same; *p; p++)
        if (*p == '/') sb_put(&path, "../");
    if (to[same]) sb_printf(&path, "%s/", to + same + 1);
    return path.data ? path.data : "";
}

static bool is_ours(const char *path)
{
    char *had = sys_read_file(path, NULL);
    const bool ours = had && strncmp(had, UNREAL_API_MARK, strlen(UNREAL_API_MARK)) == 0;
    free(had);
    return ours;
}

static bool write_header(const header *h, const header *all, const int count, const char *macro)
{
    sb text = {0};
    static const char include[] = "#include \"";
    for (const char *p = h->text; p < h->end;) {
        if (strncmp(p, UNREAL_API_MACRO, strlen(UNREAL_API_MACRO)) == 0) {
            sb_put(&text, macro);
            p += strlen(UNREAL_API_MACRO);
            continue;
        }
        if (strncmp(p, include, strlen(include)) == 0 && p[-1] == '\n') {
            p += strlen(include);
            sb_put(&text, include);
            for (int i = 0; i < count; i++) {
                const char *file = strrchr(all[i].path, '/') + 1;
                if (strncmp(p, file, strlen(file)) == 0 && p[strlen(file)] == '"') sb_put(&text, from_to(folder_of(h->path), folder_of(all[i].path)));
            }
            continue;
        }
        sb_putn(&text, p++, 1);
    }
    if (sys_exists(h->path) && !is_ours(h->path)) {
        say_error("%s isn't purr's, and the C++ of your .purr files' %s goes there", h->path, h->name);
        say_note("rename your file, or %s in the .purr file", h->name);
        return false;
    }
    return stage_write(h->path, text.data, text.len);
}

// The headers of `text`, purr_unreal_headers', each beside the project's own file it's from, or in its main module
static bool write_headers(const char *project, const char *sources, const char *text)
{
    const place modules = under(sources, ".Build.cs");
    VEC(header) all = {0};
    VEC(const char *) macros = {0};
    for (const char *p = text; *p == '\x01';) {
        const char *tab = strchr(p, '\t'), *line = strchr(p, '\n');
        header h = {.name = str_to_cstr((str){p + 1, (int)(tab - p - 1)}), .text = line + 1};
        const char *from = joined(str_to_cstr((str){tab + 1, (int)(line - tab - 1)}), "", "");
        p = strchr(line, '\x01');
        if (!p) p = line + strlen(line);
        h.end = p;
        const char *module = *from ? module_of(&modules, from) : main_module(&modules, project);
        if (!module && *from) {
            say_error("%s is in no C++ module, so C++ can't have what it shares", from);
            say_note("move it into a module's folder, one with a .Build.cs, as Source/<your game>/%s", strrchr(from,
                     '/') + 1);
            return false;
        }
        if (!module) {
            say_warning("the project has no C++, so nothing can call what the packages in its purr.packages share");
            say_note("add a C++ class with the editor's Tools > New C++ Class, which makes the project a module");
            return true;
        }
        const char *folder = folder_of(*from ? from : module);
        if (!*from && sys_is_dir(joined(folder, "/Public", ""))) folder = joined(folder, "/Public", "");
        h.path = joined(joined(folder, "/", h.name), ".purr.h", "");
        vec_push(all, h);
        vec_push(macros, macro_of(module));
    }
    bool ok = true;
    for (int i = 0; i < all.count; i++) ok &= write_header(&all.items[i], all.items, all.count, macros.items[i]);
    const place had = under(sources, ".purr.h");
    for (int i = 0; ok && i < had.files.count; i++) { // Of a namespace that's gone, or now elsewhere
        const char *path = joined(had.files.items[i], "", "");
        bool written = false;
        for (int k = 0; k < all.count; k++) written |= strcmp(all.items[k].path, path) == 0;
        if (!written && is_ours(path) && !sys_remove(path)) {
            say_error("can't delete %s, which nothing shares any more", path);
            ok = false;
        }
    }
    return ok;
}

bool unreal_shared(const char *folder, const char *out)
{
    const char *project = joined(path_absolute(folder), "", "");
    if (!sys_is_dir(project)) {
        say_error("there's no folder %s", folder);
        return false;
    }
    const char *sources = joined(project, "/Source", "");
    stage_paths own = {0};
    say_read(sources, ".purr");
    say_read(joined(project, "/purr.packages", ""), NULL); // Also where there's none yet
    char *text = purr_unreal_headers(project, sources, &own);
    const bool ok = text && write_headers(project, sources, text) && (!out || stage_put(joined(sources, "/", ""), &own, joined(out, "/shared", "")));
    free(text);
    return ok;
}
