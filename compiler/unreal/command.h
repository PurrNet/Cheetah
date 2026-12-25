#pragma once

// `purr unreal <Source folder> -o <folder>`: the project's simulated C++ as <folder>/game.purr, with the map purrc says
// its errors at the C++'s lines by (game.purr.map). Both are left alone where nothing in them changed. With --project <folder>, what the project shares
// from Purr first becomes its C++ headers (shared.h), and its .purr files are put in <folder>/shared; `purr unreal --shared
// <project>` writes the headers alone.
int purr_unreal(int argc, char **argv);
