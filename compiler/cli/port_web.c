// `purr port` for a web game. The porter is a program of @purrnet/vite's (bin/purr-port.mjs): the front end that builds the game
// says what its classes need, so the one that runs is the project's own package's. This finds the project by its tsconfig.json
// and the package above it as Node would, and runs the porter with the arguments as they were given.

#include "port_web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "say.h"
#include "sys.h"

static const char package[] = "node_modules/@purrnet/vite";

bool port_is_typescript(const char *path)
{
    static const char *const endings[] = {".ts", ".tsx", ".mts", ".cts"};
    const size_t n = strlen(path);
    for (size_t i = 0; i < sizeof endings / sizeof *endings; i++) {
        const size_t tail = strlen(endings[i]);
        if (n > tail && strcmp(path + n - tail, endings[i]) == 0) return true;
    }
    return false;
}

// The folder `from`, or the first above it, that has `name`; NULL for none. malloc'd.
static char *above(const char *from, const char *name)
{
    char *at = path_absolute(from);
    while (at && *at) {
        char *has = path_join(at, name);
        const bool found = sys_exists(has);
        free(has);
        if (found) return at;
        char *up = path_dir(at);
        if (!up || strlen(up) >= strlen(at)) {
            free(up);
            break;
        }
        free(at);
        at = up;
    }
    free(at);
    return NULL;
}

// The project that a file `purr port --json` wrote is of, where that is a web one
static char *shown_project(const char *path)
{
    size_t size = 0;
    char *text = sys_read_file(path, &size), *project = NULL;
    const json *read = text ? json_parse(text, size) : NULL;
    const char *named = read ? json_str(json_get(read, "project")) : NULL;
    if (named) {
        char *config = path_join(named, "tsconfig.json");
        if (sys_exists(config)) project = path_absolute(named);
        free(config);
    }
    json_release();
    free(text);
    return project;
}

char *port_web_project(const char *path, const bool shown, const bool in_unity)
{
    if (shown) return shown_project(path);
    return in_unity && !port_is_typescript(path) ? NULL : above(path, "tsconfig.json");
}

int port_web(const char *project, const int argc, char **argv)
{
    char *has = above(project, package);
    if (!has) {
        say_error("%s has no @purrnet/vite. Run `npm install -D @purrnet/vite` there, then run port again", project);
        return 1;
    }
    char *folder = path_join(has, package), *porter = path_join(folder, "bin/purr-port.mjs"), *node = sys_which("node");
    int code = 1;
    if (!sys_exists(porter)) {
        say_error("the project's @purrnet/vite (%s) can't port. Update it with `npm install -D @purrnet/vite@latest`", folder);
    } else if (!node) {
        say_error("port needs Node.js for a web game. Install it from https://nodejs.org, then run port again");
    } else {
        const char **args = malloc(sizeof *args * (size_t)(argc + 1));
        if (!args) abort();
        int n = 0;
        args[n++] = node;
        args[n++] = porter;
        for (int i = 2; i < argc; i++) args[n++] = argv[i];
        args[n] = NULL;
        code = sys_run(args, NULL, false);
        if (code < 0) {
            say_error("couldn't start the porter with Node.js (%s)", node);
            code = 1;
        }
        free(args);
    }
    free(node);
    free(porter);
    free(folder);
    free(has);
    return code;
}
