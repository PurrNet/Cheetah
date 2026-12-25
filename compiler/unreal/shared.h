#pragma once

#include <stdbool.h>

// What an Unreal project shares with it from Purr, its .purr files under Source and the packages of its purr.packages,
// as C++: each namespace's header, `Combat.purr.h`, beside the first file that
// declares it, or in the project's main module for a package's. Only what changed is written, and the header of a
// namespace that's gone is deleted. With `out`, the .purr files are put under <out>/shared too, for the match's build.
// False after saying what's wrong.
bool unreal_shared(const char *project, const char *out);
