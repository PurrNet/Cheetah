#pragma once

// `purr runtime <dotnet|godot|node> <version>`: the folder of that version's own Linux x86_64 build, fetched once a
// machine from who makes it. The check of who joins beside a dedicated server runs on one, and
// a server for Linux built on another system can't have a copy of this one's. argv is the command line as main has it,
// `runtime` at argv[1]. Prints the folder alone, for the engines' builds to read; 1 after saying why it can't be had.
int purr_runtime(int argc, char **argv);
