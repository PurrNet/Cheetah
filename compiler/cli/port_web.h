#pragma once

#include <stdbool.h>

// `purr port` for a web game: its TypeScript classes made simulated by the porter of the project's own @purrnet/vite.

// The folder whose tsconfig.json has `path` in it, where that is a web project's: a TypeScript file, a folder that is in no Unity
// project, or (`shown`) a file `purr port --json` wrote of one. malloc'd; NULL for a Unity project's, or no project's.
char *port_web_project(const char *path, bool shown, bool in_unity);

// Whether `path` is a TypeScript file by its name
bool port_is_typescript(const char *path);

// Runs the porter of `project` with the command line's arguments (argv as main has it, `port` at argv[1]): its exit code
int port_web(const char *project, int argc, char **argv);
