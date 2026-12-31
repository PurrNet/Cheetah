#include "command.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../cli/sys.h"
#include "say.h"
#include "shared.h"
#include "unreal.h"

static const char usage[] = "usage: purr unreal <Source folder>... -o <folder> [--title <name>] [--level <the open level's name>] [--physics] [--attached] [--level-parents] [--animator] [--avoidance] [--obstacles] [--links] [--life-spans] [--centered] [--gravity <cm/s2>]\n"
                            "                   [--max-angular-velocity <degrees a second>]\n"
                            "                   [--library <folder>] [--library-class <name>]...\n"
                            "                   [--tick-rate <1 to 1000>] [--max-players <1 to 65536>] [--timeout <2 to 3600>]\n"
                            "                   [--late-joiners <always, never or 1 to 3600 seconds>] [--host-migration] [--owners-alone] [--max-rewind <seconds>]\n"
                            "                   [--prediction <rollback, delay or owned>] [--prediction-range <cm>] [--no-early-inputs]\n"
                            "                   [--object-channels <number>,<number>...] [--project <the .uproject's folder>]\n"
                            "       purr unreal --shared <the .uproject's folder>\n";

typedef struct found {
    VEC(source) files;
    VEC(const char *) classes; // Of the library's, those the level names
    const char *folder;
} found;

// The C++ purr reads: the project's folders are watched for these (say_read), so another kind is added here alone
static const char *const kinds[] = {".h", ".cpp", ".inl"};
static const char kinds_said[] = ".h .cpp .inl";

static bool ends(const char *name, const char *with)
{
    const size_t n = strlen(name), w = strlen(with);
    return n > w && strcmp(name + n - w, with) == 0;
}

static void look(void *user, const char *name, const bool is_dir)
{
    found *f = user;
    bool ours = is_dir;
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) ours |= ends(name, kinds[i]);
    if (!ours) return;
    char *path = path_join(f->folder, name);
    for (char *c = path; *c; c++)
        if (*c == '\\') *c = '/';
    if (is_dir) {
        const char *had = f->folder;
        f->folder = path;
        sys_list(path, look, f);
        f->folder = had;
        return;
    }
    size_t size;
    char *read = sys_read_file(path, &size);
    if (!read) {
        say_error("can't read %s", path);
        return;
    }
    const source s = {.path = path, .text = read, .len = size, .authored = true};
    vec_push(f->files, s);
}

static int by_path(const void *a, const void *b)
{
    return strcmp(((const source *)a)->path, ((const source *)b)->path);
}

static bool write_changed(const char *folder, const char *name, const sb *text)
{
    char *path = path_join(folder, name);
    size_t size = 0;
    const char *data = text->data ? text->data : "";
    char *had = sys_read_file(path, &size);
    const bool same = had && size == text->len && memcmp(had, data, size) == 0;
    free(had);
    const bool ok = same || sys_write_file(path, data, text->len);
    if (!ok) say_cant_write(path);
    free(path);
    return ok;
}

static bool names(const source *s, const char *word)
{
    const size_t n = strlen(word);
    for (size_t i = 0; i + n <= s->len; i++)
        if (memcmp(s->text + i, word, n) == 0) return true;
    return false;
}

// The plugin's own simulated classes, a file a class, of those the project's code or its level names, or one of these does:
// unreal_lower leaves out one that only code of this machine's names
static void take_library(found *f, const found *library)
{
    const int own = f->files.count;
    VEC(source) taken = {0};
    for (int i = library->files.count; i-- > 0;) { // One names those before it alone: UPurrPathFollowing walks a UPurrCharacterMovement
        const source *s = &library->files.items[i];
        const char *name = strrchr(s->path, '/') + 1, *end = strrchr(name, '.');
        char *word = arena_alloc((size_t)(end - name) + 1);
        memcpy(word, name, (size_t)(end - name));
        word[end - name] = '\0';
        bool named = false;
        for (int k = 0; k < own && !named; k++) named = names(&f->files.items[k], word);
        for (int k = 0; k < taken.count && !named; k++) named = names(&taken.items[k], word);
        for (int k = 0; k < library->classes.count && !named; k++) named = strstr(library->classes.items[k], word) != NULL;
        if (named) vec_push(taken, *s);
    }
    for (int i = taken.count; i-- > 0;) vec_push(f->files, taken.items[i]);
}

// The whole number `said`, from `least` to `most`. False, with an error said, for anything else
static bool whole_of(const char *flag, const char *said, const long least, const long most, int *into)
{
    char *end;
    const long n = strtol(said, &end, 10);
    if (end == said || *end || n < least || n > most) {
        say_error("%s takes a whole number from %ld to %ld, not '%s'", flag, least, most, said);
        return false;
    }
    *into = (int)n;
    return true;
}

// "0,1,2,5": the collision channels that are kinds of object, as bits. Unreal's own six where the project adds none
static bool channels_of(const char *said, long long *into)
{
    *into = 0;
    for (const char *at = said;; at++) {
        char *end;
        const long n = strtol(at, &end, 10);
        if (end == at || n < 0 || n > 29 || (*end && *end != ',')) {
            say_error("--object-channels takes the numbers of collision channels, 0 to 29, with commas between, not '%s'", said);
            return false;
        }
        *into |= 1LL << n;
        at = end;
        if (!*at) return true;
    }
}

int purr_unreal(const int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[2], "--shared") == 0) return unreal_shared(argv[3], NULL) ? 0 : 1;
    const char *out = NULL, *project = NULL;
    unreal_game game = {.title = "Game", .level = "Main", .gravity = -980, .top_spin = 3600, .tick_rate = 60, .max_players = 16, .timeout = 5, .late_join_limit = 20, .objects = 0xE7};
    found f = {0}, library = {0};
    VEC(const char *) folders = {0};
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out = argv[++i];
        else if (strcmp(argv[i], "--project") == 0 && i + 1 < argc) project = argv[++i];
        else if (strcmp(argv[i], "--title") == 0 && i + 1 < argc) game.title = argv[++i];
        else if (strcmp(argv[i], "--level") == 0 && i + 1 < argc) game.level = argv[++i];
        else if (strcmp(argv[i], "--physics") == 0) game.physics = true;
        else if (strcmp(argv[i], "--attached") == 0) game.attached = true;
        else if (strcmp(argv[i], "--level-parents") == 0) game.level_parents = true;
        else if (strcmp(argv[i], "--animator") == 0) game.animator = true;
        else if (strcmp(argv[i], "--life-spans") == 0) game.life_spans = true;
        else if (strcmp(argv[i], "--centered") == 0) game.centered = true;
        else if (strcmp(argv[i], "--avoidance") == 0) game.avoids = true;
        else if (strcmp(argv[i], "--obstacles") == 0) game.obstacles = true;
        else if (strcmp(argv[i], "--links") == 0) game.links = true;
        else if (strcmp(argv[i], "--constraints") == 0) game.constraints = true;
        else if (strcmp(argv[i], "--host-migration") == 0) game.host_migration = true;
        else if (strcmp(argv[i], "--owners-alone") == 0) game.owners_alone = true;
        else if (strcmp(argv[i], "--no-early-inputs") == 0) game.late_inputs = true;
        else if (strcmp(argv[i], "--tick-rate") == 0 && i + 1 < argc) {
            if (!whole_of("--tick-rate", argv[++i], 1, 1000, &game.tick_rate)) return 2;
        } else if (strcmp(argv[i], "--max-players") == 0 && i + 1 < argc) {
            if (!whole_of("--max-players", argv[++i], 1, 65536, &game.max_players)) return 2;
        } else if (strcmp(argv[i], "--timeout") == 0 && i + 1 < argc) {
            if (!whole_of("--timeout", argv[++i], 2, 3600, &game.timeout)) return 2;
        } else if (strcmp(argv[i], "--late-joiners") == 0 && i + 1 < argc) {
            const char *said = argv[++i];
            game.late_joiners = strcmp(said, "always") == 0 ? "AlwaysChecked" : strcmp(said, "never") == 0 ? "NeverChecked" : NULL;
            char *end;
            const long seconds = strtol(said, &end, 10);
            if (!game.late_joiners && (end == said || *end || seconds < 1 || seconds > 3600)) {
                say_error("--late-joiners takes always, never, or a whole number of seconds from 1 to 3600, not '%s'", said);
                return 2;
            }
            game.late_join_limit = game.late_joiners ? 20 : (int)seconds;
        } else if (strcmp(argv[i], "--max-rewind") == 0 && i + 1 < argc) {
            char *end;
            game.max_rewind = strtof(argv[++i], &end);
            if (end == argv[i] || *end || !(game.max_rewind >= 0 && game.max_rewind < 1e6f)) {
                say_error("--max-rewind takes seconds, 0 or more, not '%s'", argv[i]);
                return 2;
            }
        } else if (strcmp(argv[i], "--prediction") == 0 && i + 1 < argc) {
            const char *said = argv[++i];
            if (strcmp(said, "rollback") == 0) game.prediction = NULL;
            else if (strcmp(said, "delay") == 0) game.prediction = "Delay";
            else if (strcmp(said, "owned") == 0) game.prediction = "Owned";
            else {
                say_error("--prediction takes rollback, delay or owned, not '%s'", said);
                return 2;
            }
        } else if (strcmp(argv[i], "--prediction-range") == 0 && i + 1 < argc) {
            char *end;
            game.prediction_range = strtof(argv[++i], &end);
            if (end == argv[i] || *end || !(game.prediction_range >= 0 && game.prediction_range < 1e30f)) {
                say_error("--prediction-range takes centimeters, 0 or more, not '%s'", argv[i]);
                return 2;
            }
        }
        else if (strcmp(argv[i], "--object-channels") == 0 && i + 1 < argc) {
            if (!channels_of(argv[++i], &game.objects)) return 2;
        } else if (strcmp(argv[i], "--library") == 0 && i + 1 < argc) {
            library.folder = path_absolute(argv[++i]);
            if (sys_is_dir(library.folder)) sys_list(library.folder, look, &library);
        } else if (strcmp(argv[i], "--library-class") == 0 && i + 1 < argc) vec_push(library.classes, argv[++i]);
        else if (strcmp(argv[i], "--gravity") == 0 && i + 1 < argc) game.gravity = strtof(argv[++i], NULL);
        else if (strcmp(argv[i], "--max-angular-velocity") == 0 && i + 1 < argc) {
            char *end;
            game.top_spin = strtof(argv[++i], &end);
            if (end == argv[i] || *end || !(game.top_spin >= 0 && game.top_spin <= 1e9f)) {
                say_error("--max-angular-velocity takes degrees a second, 0 or more, not '%s'", argv[i]);
                return 2;
            }
        }
        else if (argv[i][0] == '-') {
            say_error("unreal doesn't take '%s'\n%s", argv[i], usage);
            return 2;
        } else {
            f.folder = path_absolute(argv[i]);
            if (!sys_is_dir(f.folder)) {
                say_error("there's no folder %s", argv[i]);
                return 1;
            }
            vec_push(folders, f.folder);
        }
    }
    if (!out || !folders.count) {
        say_error("unreal needs a folder of C++ and where to write its Purr\n%s", usage);
        return 2;
    }
    // What a change to makes the match an older one, whether this lowers it or refuses it. unreal_shared says its own
    for (int i = 0; i < folders.count; i++) say_read(folders.items[i], kinds_said);
    if (project && !unreal_shared(project, out)) return 1; // Before they're read, as it writes headers among them
    for (int i = 0; i < folders.count; i++) {
        f.folder = folders.items[i];
        sys_list(f.folder, look, &f);
    }
    if (f.files.count) qsort(f.files.items, (size_t)f.files.count, sizeof *f.files.items, by_path);
    if (library.files.count) qsort(library.files.items, (size_t)library.files.count, sizeof *library.files.items, by_path);
    game.own = f.files.count;
    game.asked = library.classes.items;
    game.asked_count = library.classes.count;
    take_library(&f, &library); // Last, so that what they do each tick is after what the project's own asks of them
    unreal_match made = {0};
    if (!unreal_lower(f.files.items, f.files.count, &game, &made)) return 1;
    if (!sys_mkdirs(out)) {
        say_error("can't create %s", out);
        return 1;
    }
    // purr adds the built-in packages the match names; an older version of the plugin's purr listed them here
    char *packages = path_join(out, "purr.packages");
    remove(packages);
    free(packages);
    return write_changed(out, "game.purr", &made.purr) && write_changed(out, "game.purr.map", &made.map) && write_changed(out, "game.fields", &made.fields)
        && write_changed(out, "game.asks", &made.asks) ? 0 : 1;
}
