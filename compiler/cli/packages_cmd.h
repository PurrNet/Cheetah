#pragma once

#include <stdbool.h>

// `purr add`, `purr update` and `purr eject`: changing the purr.packages of the game in
// `folder` (see packages.h). Each then checks that the game builds with what
// its packages need, which the game needn't list. Return the exit code.

// Adds a package: from git (a URL or a source, with @ref to follow a branch
// or version, at that ref's newest commit), or a folder on this machine.
int purr_add(const char *folder, const char *what);

// Downloads the packages from git that the game builds with, what its
// packages need included, and this machine doesn't have yet, each at its commit, with nothing built: what a build would
// download as it starts, so one after it needs no network.
int purr_fetch(const char *folder);

// Moves each named package (by its name, its repository's, or its source),
// or with none every package from git, to the newest commit of what it
// follows.
int purr_update(const char *folder, const char *const *names, int count);

// Copies one of the game's packages (named as for purr_update), from git or
// one that comes with purr, into packages/ in the game's folder, and makes
// its line that folder: the package is the game's own to change from there.
int purr_eject(const char *folder, const char *name);

