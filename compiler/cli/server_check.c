#include "server_check.h"

#include <stdlib.h>
#include <string.h>

#include "../../platform/src/beside.h"
#include "say.h"
#include "sys.h"

#define PATIENCE_MS 300000 // As the server waits for its first answer: an engine of a big project takes a while to load
#define LINE_MOST (1 << 20) // A program that prints without a line's end is said in parts of this many characters

// The server's path without a Windows program's extension, and `extension` in its place
static char *beside_server(const char *server, const char *extension)
{
    size_t n = strlen(server);
    if (n > 4 && (strcmp(server + n - 4, ".exe") == 0 || strcmp(server + n - 4, ".EXE") == 0)) n -= 4;
    char *path = malloc(n + strlen(extension) + 1);
    if (!path) abort();
    memcpy(path, server, n);
    strcpy(path + n, extension);
    return path;
}

bool server_check_clear(const char *program)
{
    char *file = beside_server(program, ".authenticator"), *folder = beside_server(program, ".auth");
    // The file first: a server started meanwhile lets no one in, rather than asking half a program
    const char *left = !sys_remove_tree(file) ? file : !sys_remove_tree(folder) ? folder : NULL;
    if (left) say_error("can't delete %s, an older build's check of who joins. Stop the server that uses it, then build again", left);
    free(file);
    free(folder);
    return !left;
}

typedef struct {
    const char *folder;
    bool found;
} libraries;

static void look(void *user, const char *name, const bool is_dir)
{
    libraries *l = user;
    if (l->found) return;
    char *path = path_join(l->folder, name);
    if (is_dir) {
        libraries in = {path, false};
        sys_list(path, look, &in);
        l->found = in.found;
    } else {
        const char *so = strstr(name, ".so");
        l->found = so && (so[3] == 0 || so[3] == '.');
    }
    free(path);
}

// Whether the game's half of the check has libraries of Linux', which nothing here can load
static bool leans_on_linux(const char *server)
{
    char *game = beside_server(server, ".auth/game");
    libraries l = {game, false};
    if (sys_is_dir(game)) sys_list(game, look, &l);
    free(game);
    return l.found;
}

// Reads what it prints until it says it's ready. NULL then, or what became of it
static const char *wait_ready(beside *b)
{
    char *line = NULL;
    size_t n = 0, room = 0;
    const char *became = NULL;
    const int64_t until = sys_now_ms() + PATIENCE_MS;
    for (;;) {
        const bool over = beside_ended(b); // Before reading, so what it said last is read
        char data[4096];
        for (size_t got; (got = beside_read(b, data, sizeof data)) > 0;) {
            for (size_t i = 0; i < got; i++) {
                if (data[i] == '\r') continue;
                if (n + 1 >= room) {
                    room = room ? room * 2 : 256;
                    char *grown = realloc(line, room);
                    if (!grown) abort();
                    line = grown;
                }
                const bool end = data[i] == '\n';
                if (!end) line[n++] = data[i];
                if (!end && n < LINE_MOST) continue;
                line[n] = 0;
                n = 0;
                if (strcmp(line, BESIDE_ANSWER BESIDE_READY) == 0) goto done;
                say_plain("%s", line);
            }
        }
        if (over) became = "ended before it could check a player";
        else if (sys_now_ms() >= until) became = "couldn't check a player after 5 minutes";
        if (became) {
            if (n) say_plain("%.*s", (int)n, line); // It ended in the middle of a line
            break;
        }
        beside_nap();
    }
done:
    free(line);
    return became;
}

int purr_server_check(const int argc, char **argv)
{
    const char *said = argc == 5 && strcmp(argv[3], "--with") == 0 ? argv[4] : NULL;
    if ((argc != 3 && !said) || argv[2][0] == '-') {
        say_error("server-check takes a built server, like `purr server-check build/mygame-server`");
        return 2;
    }
    char *server = path_absolute(argv[2]), *file = beside_server(server, ".authenticator");
    char *from_here = said && said[0] != '/' && strpbrk(said, "/\\") ? path_absolute(said) : NULL; // It runs in the server's folder
    const char *with = from_here ? from_here : said;
    int code = 1;
    if (!sys_exists(file)) {
        say_error("there's no %s, so this server has no check of who joins. Set the game's authenticator and build the server again, or start "
                  "it with --authenticator \"<command>\" or --anonymous", file);
    } else if (with && leans_on_linux(server)) {
        code = 0; // Tried by the server itself, as it starts
    } else {
        beside b = {0};
        char why[256] = "";
        const char *what = NULL;
        if (!beside_name(&b, NULL, file, with)) what = "it names none";
        else if (!beside_start(&b, why, sizeof why)) what = why;
        if (what) say_error("can't start the program that %s names (%s). Build the server again", file, what);
        else {
            what = wait_ready(&b);
            if (what) {
                say_error("the program that checks who joins (%s) %s, and a server whose check doesn't start lets nobody in. What it said is "
                          "above. If it only needs what the server's own machine has, like a key in its environment, it starts there. It runs "
                          "without the game: if its constructor uses the game's scene, page or editor, use those where a player is checked, and "
                          "build the server again", file, what);
                beside_forget(&b, true);
            } else {
                beside_stop(&b);
                code = 0;
            }
        }
        beside_free(&b);
    }
    free(from_here);
    free(file);
    free(server);
    return code;
}
