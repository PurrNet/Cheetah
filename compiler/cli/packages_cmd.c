#include "packages_cmd.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fetch.h"
#include "common.h"
#include "packages.h"
#include "say.h"
#include "sys.h"

static char *dup(const char *s)
{
    const size_t n = strlen(s) + 1;
    char *out = malloc(n);
    if (!out) abort();
    memcpy(out, s, n);
    return out;
}

static bool same_text(const char *a, const char *b)
{
    for (;; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        if (!*a) return true;
    }
}

static bool same_path(const char *a, const char *b)
{
#ifdef _WIN32
    return same_text(a, b); // Windows paths ignore case
#else
    return strcmp(a, b) == 0;
#endif
}

static void report(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)user;
    if (line > 0) say_error_at(where, line, 0, "%s", message);
    else say_error_at(where, 0, 0, "%s", message);
    if (note) say_note("%s", note);
}

// ---------------------------------------------------------------------------
// The file as text, so what's around the lines that change (comments, order,
// blank lines) stays as it is.

typedef struct packages_text {
    char *path;
    char *text;
    const char *newline; // "\r\n" in a file that has them
} packages_text;

static packages_text load(const char *folder)
{
    packages_text t = {path_join(folder, PACKAGES_FILE), NULL, "\n"};
    t.text = sys_read_file(t.path, NULL);
    if (!t.text) t.text = dup("");
    if (strstr(t.text, "\r\n")) t.newline = "\r\n";
    return t;
}

static bool save(packages_text *t)
{
    const bool ok = sys_write_text(t->path, t->text);
    if (!ok) say_error("can't write %s; check file and folder permissions and free disk space", t->path);
    free(t->path);
    free(t->text);
    return ok;
}

static void append(packages_text *t, const char *line)
{
    const size_t n = strlen(t->text);
    const bool ends = n == 0 || t->text[n - 1] == '\n';
    const size_t size = n + strlen(line) + 8;
    char *out = malloc(size);
    if (!out) abort();
    snprintf(out, size, "%s%s%s%s", t->text, ends ? "" : t->newline, line, t->newline);
    free(t->text);
    t->text = out;
}

static bool is_space(const char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

// Puts `commit` on line `number`: in place of its second word, before any
// comment, or after its first word if it has none.
static void set_commit(packages_text *t, const int number, const char *commit)
{
    char *line = t->text;
    for (int i = 1; i < number && line; i++) {
        line = strchr(line, '\n');
        if (line) line++;
    }
    if (!line) return;
    size_t end = strcspn(line, "\n");
    for (size_t i = 0; i < end; i++) {
        if (line[i] == '#' && (i == 0 || is_space(line[i - 1]))) {
            end = i;
            break;
        }
    }
    size_t first = 0;
    while (first < end && is_space(line[first])) first++;
    while (first < end && !is_space(line[first])) first++;
    size_t second = first;
    while (second < end && is_space(line[second])) second++;
    size_t second_end = second;
    while (second_end < end && !is_space(line[second_end])) second_end++;
    const bool has_second = second_end > second;
    const size_t from = (size_t)(line - t->text) + (has_second ? second : first);
    const size_t to = (size_t)(line - t->text) + (has_second ? second_end : first);
    const size_t size = strlen(t->text) + strlen(commit) + 2;
    char *out = malloc(size);
    if (!out) abort();
    snprintf(out, size, "%.*s%s%s%s", (int)from, t->text, has_second ? "" : " ", commit, t->text + to);
    free(t->text);
    t->text = out;
}

// ---------------------------------------------------------------------------

// Every package line of a file, in the file's order: this build's, and those
// a false #if leaves out of it, which these commands keep up as well.
// `count` is how many; free the list.
static const package_line **every_line(const packages_file *f, int *count)
{
    const int n = f->count + f->off_count;
    const package_line **all = malloc(sizeof *all * (size_t)(n + 1));
    if (!all) abort();
    int a = 0;
    int b = 0;
    for (int i = 0; i < n; i++) {
        const bool on = b == f->off_count || (a < f->count && f->lines[a].line < f->off[b].line);
        all[i] = on ? &f->lines[a++] : &f->off[b++];
    }
    *count = n;
    return all;
}

// What to call a line's package: its name, when it's here to read, or else
// its source. malloc'd.
static char *package_name(const package_line *line, const char *folder)
{
    char *dir = packages_folder(line, folder);
    char *name = NULL;
    if (dir) {
        packages_file pf;
        packages_read(dir, &pf, NULL, NULL);
        if (pf.name) name = dup(pf.name);
        packages_free_file(&pf);
        free(dir);
    }
    return name ? name : dup(line->source);
}

// Resolves the game's packages, with what they need, getting what isn't here
// yet: a command that changed the file fails when the game can't build with it.
// False after saying what went wrong.
static bool resolves(const char *folder)
{
    game_packages packages;
    const bool ok = packages_resolve(folder, &packages, fetch_package, report, NULL);
    packages_free(&packages);
    return ok;
}

// The ref's own name: main for refs/heads/main, v1.4.2 for refs/tags/v1.4.2.
static const char *short_ref(const char *name)
{
    if (strncmp(name, "refs/heads/", 11) == 0) return name + 11;
    if (strncmp(name, "refs/tags/", 10) == 0) return name + 10;
    return name;
}

// The newest commit of what `line` follows, saying what's wrong if there's none.
static const char *newest_commit(const git_refs *refs, const char *source, const char *ref, const char **found)
{
    const char *commit = git_refs_resolve(refs, ref, found);
    if (commit) return commit;
    char *repo = packages_repo(source);
    if (ref) {
        say_error("%s has no branch or tag called %s", repo, ref);
        say_note("use a branch, like @main, or a version, like @v1 for the newest v1.x.y tag");
    } else {
        say_error("%s has no default branch", repo);
        say_note("name a branch, like %s@main", source);
    }
    free(repo);
    return NULL;
}

int purr_add(const char *folder, const char *what)
{
    char *source = NULL;
    char *ref = NULL;
    // A package that comes with purr, as its name is said (Box2D) or as its line is written (box2d)
    char *typed = dup(what);
    bool word = isalpha((unsigned char)typed[0]);
    for (const char *c = typed; *c && word; c++) word = isalnum((unsigned char)*c);
    for (char *c = typed; *c && word; c++) *c = (char)tolower((unsigned char)*c);
    const bool parsed = packages_parse_source(typed, &source, &ref);
    free(typed);
    if (!parsed) {
        say_error("'%s' isn't a package source", what);
        say_note("use a git repository, like github.com/owner/repo or github.com/owner/repo@main; a folder, "
                 "like ../shared; or a built-in package's name");
        return 2;
    }
    const bool builtin = packages_is_builtin(source);
    if (builtin && ref) {
        say_error("a built-in package can't follow a branch or version");
        say_note("use `%s` alone; its version comes with purr", source);
        return 2;
    }
    packages_file game;
    if (!packages_read(folder, &game, report, NULL)) return 1;
    if (builtin && !packages_builtin_exists(source)) {
        char *note = packages_builtin_unknown(source, game.folder);
        say_error("there's no built-in package called %s", source);
        say_note("%s", note);
        free(note);
        return 1;
    }
    package_line line = {0, source, ref, NULL, packages_is_local(source), builtin};
    int every = 0;
    const package_line **all = every_line(&game, &every);
    for (int i = 0; i < every; i++) {
        const package_line *other = all[i];
        bool same = other->local == line.local && other->builtin == line.builtin;
        if (same && !line.local) same = strcmp(other->source, source) == 0;
        if (same && line.local) {
            char *a = packages_folder(other, game.folder);
            char *b = packages_folder(&line, game.folder);
            same = same_path(a, b);
            free(a);
            free(b);
        }
        if (!same) continue;
        char *name = package_name(other, game.folder);
        say_done("%s is already in purr.packages, on line %d", name, other->line);
        if (!other->local && !other->builtin) say_note("`purr update %s` moves it to the newest commit", name);
        free(name);
        return resolves(folder) ? 0 : 1;
    }

    git_refs refs = {0};
    const char *found = NULL;
    if (!line.local && !line.builtin) {
        char *repo = packages_repo(source);
        const bool listed = fetch_refs(repo, &refs);
        free(repo);
        if (!listed) return 1;
        const char *commit = newest_commit(&refs, source, ref, &found);
        if (!commit) return 1;
        line.commit = dup(commit);
        char *repo_dir = packages_repo_dir(&line);
        const bool here = packages_fetched(repo_dir) || fetch_package(NULL, &line, repo_dir);
        free(repo_dir);
        if (!here) return 1;
    }
    char *dir = packages_folder(&line, game.folder);
    if (!sys_is_dir(dir)) {
        say_error("%s isn't a folder", line.local ? source : dir);
        say_note("give an existing package folder; relative paths start at the game's folder, %s", game.folder);
        return 1;
    }
    packages_file pf;
    if (!packages_read(dir, &pf, report, NULL)) {
        packages_free_file(&pf);
        git_refs_free(&refs);
        packages_free_file(&game);
        free(dir);
        free(source);
        free(ref);
        return 1;
    }
    if (!pf.name) {
        say_error("%s isn't a package: %s", source,
                pf.exists ? "its purr.packages has no `package` line" : "it has no purr.packages");
        say_note("start its purr.packages with the package's name, like `package Physics`");
        return 1;
    }

    packages_text t = load(folder);
    if (line.local && strpbrk(source, " \t#")) {
        // A folder with a space in its path is written in quotes, which the reader takes off
        const size_t size = strlen(source) + 3;
        char *text = malloc(size);
        if (!text) abort();
        snprintf(text, size, "\"%s\"", source);
        append(&t, text);
        free(text);
    } else if (line.local || line.builtin) append(&t, source);
    else {
        const size_t size = strlen(source) + (ref ? strlen(ref) : 0) + strlen(line.commit) + 3;
        char *text = malloc(size);
        if (!text) abort();
        snprintf(text, size, "%s%s%s %s", source, ref ? "@" : "", ref ? ref : "", line.commit);
        append(&t, text);
        free(text);
    }
    if (!save(&t)) return 1;
    if (line.builtin) say_done("added %s, which comes with purr", pf.name);
    else if (line.local) say_done("added %s, from %s", pf.name, source);
    else say_done("added %s, at %.7s (%s)", pf.name, line.commit, short_ref(found));
    packages_free_file(&pf);
    git_refs_free(&refs);
    free(dir);
    return resolves(folder) ? 0 : 1;
}

int purr_fetch(const char *folder)
{
    packages_file game;
    if (!packages_read(folder, &game, report, NULL)) return 1;
    packages_free_file(&game);
    game_packages packages;
    bool ok = packages_resolve(folder, &packages, fetch_package, report, NULL);
    int count = packages.count;
    // What an #if leaves out of this build is another build's, the game's lines and its packages': here too, so
    // that one needs no network either
    for (int p = -1; p < packages.count && ok; p++) {
        const packages_file *f = p < 0 ? &packages.file : &packages.items[p].file;
        for (int i = 0; i < f->off_count && ok; i++) {
            const package_line *line = &f->off[i];
            char *repo_dir = packages_repo_dir(line);
            if (repo_dir) {
                ok = packages_fetched(repo_dir) || fetch_package(NULL, line, repo_dir);
                count += p < 0;
            }
            free(repo_dir);
        }
    }
    packages_free(&packages);
    if (!ok) return 1;
    if (count == 0) say_done("purr.packages lists no packages");
    else say_done("the game's %d package%s on this machine", count, count == 1 ? " is" : "s are");
    return 0;
}

// Whether `name` names the package of `line`: by its own name, its
// repository's or its folder's, or its source.
static bool names_line(const char *name, const package_line *line, const char *folder)
{
    char *own = package_name(line, folder);
    const char *last = strrchr(line->source, '/');
    const bool match = same_text(name, own) || same_text(name, line->source) || (last && same_text(name, last + 1));
    free(own);
    return match;
}

int purr_update(const char *folder, const char *const *names, const int count)
{
    packages_file game;
    if (!packages_read(folder, &game, report, NULL)) return 1;
    if (!game.exists) {
        say_error("there's no purr.packages in %s", game.folder);
        say_note("`purr add <source>` starts one");
        return 1;
    }
    // Every line, those an #if leaves out of this build too: they're other builds' to keep up
    int every = 0;
    const package_line **all = every_line(&game, &every);
    bool *chosen = calloc((size_t)every + 1, sizeof(bool));
    if (!chosen) abort();
    for (int i = 0; i < every && count == 0; i++) chosen[i] = !all[i]->local && !all[i]->builtin;
    for (int n = 0; n < count; n++) {
        bool any = false;
        for (int i = 0; i < every; i++) {
            if (!names_line(names[n], all[i], game.folder)) continue;
            chosen[i] = any = true;
        }
        if (any) continue;
        say_error("purr.packages has no package called %s", names[n]);
        if (every > 0) {
            sb has = {0};
            for (int i = 0; i < every; i++) {
                char *name = package_name(all[i], game.folder);
                sb_printf(&has, "%s%s", i == 0 ? "" : i + 1 == every ? " and " : ", ", name);
                free(name);
            }
            say_note("it has %s", has.data);
        }
        return 1;
    }

    packages_text t = load(folder);
    bool changed = false;
    bool failed = false;
    bool any_git = false;
    for (int i = 0; i < every; i++) {
        const package_line *line = all[i];
        if (!chosen[i]) continue;
        if (line->local) {
            char *name = package_name(line, game.folder);
            say_done("%s is a local folder, so there's nothing to update", name);
            free(name);
            continue;
        }
        if (line->builtin) { // Only when it was named: with no names, these lines are left alone
            char *name = package_name(line, game.folder);
            say_done("%s is built in; update purr to update it", name);
            free(name);
            continue;
        }
        any_git = true;
        char *repo = packages_repo(line->source);
        git_refs refs;
        const char *found = NULL;
        const char *commit = fetch_refs(repo, &refs) ? newest_commit(&refs, line->source, line->ref, &found) : NULL;
        // The new commit, here to build with, and to read its name from
        package_line now = *line;
        now.commit = (char *)commit;
        char *repo_dir = commit ? packages_repo_dir(&now) : NULL;
        if (repo_dir && !packages_fetched(repo_dir) && !fetch_package(NULL, &now, repo_dir)) commit = NULL;
        free(repo_dir);
        char *name = package_name(commit ? &now : line, game.folder);
        if (!commit) {
            failed = true;
        } else if (line->commit && strcmp(line->commit, commit) == 0) {
            say_done("%s is up to date, at %.7s (%s)", name, commit, short_ref(found));
        } else {
            set_commit(&t, line->line, commit);
            changed = true;
            if (line->commit) say_done("%s %.7s -> %.7s (%s)", name, line->commit, commit, short_ref(found));
            else say_done("%s is at %.7s (%s)", name, commit, short_ref(found));
        }
        git_refs_free(&refs);
        free(repo);
        free(name);
    }
    if (count == 0 && !any_git) say_done("purr.packages has no git packages to update");
    free(chosen);
    free(all);
    if (changed && !save(&t)) return 1;
    if (!changed) {
        free(t.path);
        free(t.text);
    }
    packages_free_file(&game);
    return resolves(folder) && !failed ? 0 : 1;
}

// ---------------------------------------------------------------------------
// purr eject

// Puts `text` on line `number` in place of its source and commit: all of the
// line before any comment.
static void set_line(packages_text *t, const int number, const char *text)
{
    char *line = t->text;
    for (int i = 1; i < number && line; i++) {
        line = strchr(line, '\n');
        if (line) line++;
    }
    if (!line) return;
    size_t end = strcspn(line, "\n");
    bool comment = false;
    for (size_t i = 0; i < end; i++) {
        if (line[i] == '#' && (i == 0 || is_space(line[i - 1]))) {
            end = i;
            comment = true;
            break;
        }
    }
    while (!comment && end > 0 && is_space(line[end - 1])) end--; // A "\r" stays the line's end
    size_t from = 0;
    while (from < end && is_space(line[from])) from++;
    const size_t at = (size_t)(line - t->text);
    const size_t size = strlen(t->text) + strlen(text) + 2;
    char *out = malloc(size);
    if (!out) abort();
    snprintf(out, size, "%.*s%s%s%s", (int)(at + from), t->text, text, comment ? " " : "", t->text + at + end);
    free(t->text);
    t->text = out;
}

typedef struct copy_walk {
    const char *from;
    const char *to;
    bool top; // The package's own folder, where what purr made isn't the package's
    bool ok;
} copy_walk;

static void copy_entry(void *user, const char *name, const bool is_dir)
{
    copy_walk *w = user;
    if (!w->ok) return;
    // Not its hidden folders (.purr/, .build/, .git/), which are no part of a package
    if (w->top && ((is_dir && name[0] == '.') || strcmp(name, ".purr-fetched") == 0)) return;
    char *from = path_join(w->from, name);
    char *to = path_join(w->to, name);
    if (is_dir) {
        copy_walk inner = {from, to, false, sys_mkdirs(to)};
        if (inner.ok) sys_list(from, copy_entry, &inner);
        w->ok = inner.ok;
    } else {
        size_t size = 0;
        char *data = sys_read_file(from, &size);
        w->ok = data && sys_write_file(to, data, size);
        free(data);
    }
    if (!w->ok) say_error("can't copy %s to %s", from, to);
    free(from);
    free(to);
}

int purr_eject(const char *folder, const char *name)
{
    packages_file game;
    if (!packages_read(folder, &game, report, NULL)) return 1;
    const package_line *line = NULL;
    int every = 0;
    const package_line **all = every_line(&game, &every);
    for (int i = 0; i < every && !line; i++) {
        if (names_line(name, all[i], game.folder)) line = all[i];
    }
    free(all);
    if (!line) {
        say_error("purr.packages has no package called %s", name);
        say_note("add it first with `purr add %s`", name);
        return 1;
    }
    char *own = package_name(line, game.folder);
    if (line->local) {
        say_done("%s is already a local folder (%s); edit it there", own, line->source);
        return 0;
    }
    if (!line->builtin && !line->commit) {
        say_error("purr.packages:%d has no commit for %s", line->line, own);
        say_note("`purr update %s` adds the newest one", own);
        return 1;
    }
    if (!line->builtin) {
        char *repo_dir = packages_repo_dir(line);
        const bool here = repo_dir && (packages_fetched(repo_dir) || fetch_package(NULL, line, repo_dir));
        free(repo_dir);
        if (!here) return 1;
    }
    char *from = packages_folder(line, game.folder);
    if (!from || !sys_is_dir(from)) {
        say_error("%s isn't downloaded; run `purr fetch` first", own);
        return 1;
    }

    // packages/<its folder's name>: the last part of what the line says
    const char *last = strrchr(line->source, '/');
    const char *part = last ? last + 1 : line->source;
    const size_t size = strlen(part) + 16;
    char *source = malloc(size);
    if (!source) abort();
    snprintf(source, size, "./packages/%s", part);
    char *to = path_join(game.folder, source + 2);
    if (sys_exists(to)) {
        say_error("%s already exists, so %s wasn't copied", to, own);
        say_note("move or delete that folder to get a fresh copy");
        return 1;
    }
    copy_walk walk = {from, to, true, sys_mkdirs(to)};
    if (walk.ok) sys_list(from, copy_entry, &walk);
    else say_error("can't make the folder %s", to);
    if (!walk.ok) {
        sys_remove_tree(to);
        return 1;
    }

    packages_text t = load(folder);
    set_line(&t, line->line, source);
    if (!save(&t)) return 1;
    say_done("%s is now in %s; edit it there", own, source + 2);
    if (line->builtin) say_note("updating purr no longer updates it");
    else say_note("`purr update` no longer updates it");
    free(own);
    free(from);
    free(to);
    free(source);
    packages_free_file(&game);
    return resolves(folder) ? 0 : 1;
}
