#include "stage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/folders.h"
#include "say.h"
#include "sys.h"

static const char *joined(const char *a, const char *b, const char *c)
{
    sb text = {0};
    sb_printf(&text, "%s%s%s", a, b, c);
    for (char *p = text.data; *p; p++)
        if (*p == '\\') *p = '/';
    return text.data;
}

static bool is_shared(const char *path)
{
    static const char *const extensions[] = {".purr", ".purrgraph"};
    const size_t n = strlen(path);
    for (int i = 0; i < 2; i++) {
        const size_t e = strlen(extensions[i]);
        if (n > e && strcmp(path + n - e, extensions[i]) == 0 && path[n - e - 1] != '/') return true;
    }
    return false;
}

static int by_path(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

// ---------------------------------------------------------------------------
// The project's

typedef struct finding {
    const char *const *leave_out;
    int leave_out_count;
    stage_paths paths;
} finding;

static bool same_folder(const char *a, const char *b)
{
    for (;; a++, b++) {
        const char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
        if (!x || !y) return (!x || (x == '/' && !a[1])) && (!y || (y == '/' && !b[1]));
#ifdef _WIN32
        const bool same = (x >= 'A' && x <= 'Z' ? x + 32 : x) == (y >= 'A' && y <= 'Z' ? y + 32 : y);
#else
        const bool same = x == y;
#endif
        if (!same) return false;
    }
}

static bool enter(void *user, const char *folder)
{
    const finding *f = user;
    const size_t n = strlen(folder); // .../name/
    size_t at = n - 1;
    while (at && folder[at - 1] != '/') at--;
    if (folder[n - 2] == '~') return false;
    for (int i = 0; i < f->leave_out_count; i++) {
        const char *one = f->leave_out[i];
        if (same_folder(strpbrk(one, "/\\") ? folder : folder + at, one)) return false;
    }
    return !folder_has_file(folder, "purr.packages") && !folder_has_file(folder, ".purr-generated");
}

static void add(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    finding *f = user;
    if (is_shared(path)) vec_push(f->paths, joined(path, "", ""));
}

stage_paths stage_find(const char *folder, const char *const *leave_out, const int leave_out_count)
{
    finding f = {.leave_out = leave_out, .leave_out_count = leave_out_count};
    folder_find_files_in(folder, enter, add, &f);
    if (f.paths.count) qsort(f.paths.items, (size_t)f.paths.count, sizeof *f.paths.items, by_path);
    return f.paths;
}

// ---------------------------------------------------------------------------
// The copies

bool stage_same_text(const char *a, const char *b)
{
    for (;; a++, b++) {
        while (*a == '\r') a++;
        while (*b == '\r') b++;
        if (*a != *b) return false;
        if (!*a) return true;
    }
}

bool stage_write(const char *path, const char *text, const size_t len)
{
    char *had = sys_read_file(path, NULL);
    const bool same = had && stage_same_text(had, text);
    free(had);
    if (same) return true;
    const char *whole = joined(path, ".new", "");
    if (sys_write_file(whole, text, len) && sys_replace(whole, path)) return true;
    sys_remove(whole);
    say_cant_write(path);
    return false;
}

typedef struct listing {
    const char *folder;
    stage_paths files, links;
} listing;

static void look(void *user, const folder_entry_info *entry)
{
    listing *l = user;
    if (strcmp(entry->name, ".") == 0 || strcmp(entry->name, "..") == 0) return;
    const char *path = joined(l->folder, entry->name, "");
    if (entry->is_link) vec_push(l->links, path);
    else if (!entry->is_folder) {
        if (is_shared(path)) vec_push(l->files, path);
    } else {
        const char *had = l->folder;
        l->folder = joined(path, "/", "");
        folder_entries(l->folder, look, l);
        l->folder = had;
    }
}

// The folder itself, among what is beside it
static void look_beside(void *user, const folder_entry_info *entry)
{
    listing *l = user;
    if (entry->is_link && strcmp(entry->name, path_base(l->folder)) == 0) vec_push(l->links, l->folder);
}

// What `path` was compiled from: a graph's own text, not the Purr it stands for. NULL for one that wasn't
static const char *compiled(const char *path, size_t *len)
{
    for (int i = 0; i < diag_source_count(); i++) {
        const source *s = diag_source(i);
        if (!s->path || strcmp(s->path, path) != 0) continue;
        *len = s->graph_json ? s->graph_json_len : s->len;
        return s->graph_json ? s->graph_json : s->text;
    }
    return NULL;
}

bool stage_put(const char *folder, const stage_paths *paths, const char *to)
{
    const char *root = joined(to, "", "");
    listing there = {.folder = root};
    char *beside = path_dir(root);
    folder_entries(joined(beside, "/", ""), look_beside, &there);
    free(beside);
    if (!there.links.count) {
        there.folder = joined(root, "/", "");
        folder_entries(there.folder, look, &there);
    }
    stage_paths kept = {0};
    for (int i = 0; i < paths->count; i++) {
        const char *path = joined(root, "/", paths->items[i] + strlen(folder));
        for (int k = 0; k < there.links.count; k++) { // Written through a link, it would be a file of someone else's
            const size_t n = strlen(there.links.items[k]);
            if (strncmp(path, there.links.items[k], n) != 0 || (path[n] && path[n] != '/')) continue;
            say_error("%s is a link, and what the project shares is put there", there.links.items[k]);
            say_note("move it elsewhere");
            return false;
        }
        vec_push(kept, path);
    }
    for (int i = 0; i < there.files.count; i++) { // First, as one's name may be another's now but for its case
        bool stays = false;
        for (int k = 0; k < kept.count && !stays; k++) stays = strcmp(kept.items[k], there.files.items[i]) == 0;
        if (stays || sys_remove(there.files.items[i])) continue;
        say_error("can't delete %s, which the project shares no more", there.files.items[i]);
        return false;
    }
    for (int i = 0; i < kept.count; i++) {
        size_t len = 0;
        const char *text = compiled(paths->items[i], &len);
        char *read = text ? NULL : sys_read_file(paths->items[i], &len);
        char *into = path_dir(kept.items[i]);
        if (!text && !read) say_error("can't read %s", paths->items[i]);
        const bool ok = (text || read) && sys_mkdirs(into) && stage_write(kept.items[i], text ? text : read, len);
        free(into);
        free(read);
        if (!ok) return false;
    }
    // Which folder they're of, for the purr that builds them to name the developer's files in its messages
    return !kept.count || stage_write(joined(root, "/", SAY_COPY_OF), folder, strlen(folder));
}
