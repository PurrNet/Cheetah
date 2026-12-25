#pragma once

// What a game's simulation identity (purr_game.simulation) is made of, part by part. purrc writes a build's beside
// its identity (<name>_identity.c: purr_game.simulation_parts), and a server that refuses a join because the two
// builds differ sends its own, for the joiner to say which part differs and what to do about it
// (purr_simulation_difference, purr/session.h). A digest is the first bytes of a SHA-256: it tells two builds' parts
// apart for a sentence, and nothing else. Whether a join is taken is the 32 bytes' alone.
//
//   u8  layout       PURR_PARTS_LAYOUT                                  \
//   u8  n, n bytes   purr's version text (PURR_VERSION), at most          | the same in every layout and protocol: a
//                    PURR_PARTS_VERSION_MOST bytes                        | reader of any build reads them
//   4   purr         purr's version text and its sources                 /
//                    (PURR_SIMULATION_RUNTIME)
//   ---- layout 2, between builds of one protocol; a server answering a HELLO of another protocol sends none of it:
//   4   code         the game's simulated code, scenes and settings, but for its assets' content (purrc's
//                    program_simulation_digests)
//   4   assets       the content of the assets the simulation reads: their files' bytes (a mesh or a terrain the
//                    Unity editor exported, a file of the game's) and what build code made
//   4   c            every C file of the game and of its packages; zeros for none
//   4   symbols      the --define symbols, where they count for C; zeros where none count
//   u8  packages     how many follow, | PURR_PARTS_CUT where some were left out: for each package with C files, the
//                    game's own first, 2 bytes of its name and files
//   u8  symbols      the same: for each of the build's symbols and the ones the game's #if and define() read, by
//                    name, 2 bytes of its name, 2 of its state (defined or not, its value) and 1 of PURR_PART_*
//
// This build's own names of its packages ("" for the game's own C) and symbols are in purr_game.simulation_names,
// NUL-ended, in the block's order. They stay on this machine: what's sent names nothing of the host's but its purr.

#define PURR_PARTS_LAYOUT 2u
#define PURR_PARTS_VERSION_MOST 32u
#define PURR_PARTS_DIGEST 4u
#define PURR_PARTS_LIST_MOST 127u // Entries a list holds; PURR_PARTS_CUT says more were left out
#define PURR_PARTS_CUT 0x80u
#define PURR_PARTS_SYMBOL 5u      // A symbol's bytes in its list
// Listed as a symbol the code reads, of a game with `dev` code alone: defined in a development build, not in a release
#define PURR_PART_DEVELOPMENT "DEVELOPMENT_BUILD"
enum {
    PURR_PART_DEFINED = 1, // The build defines the symbol
    PURR_PART_READ = 2,    // The game's #if conditions or define() read it
    PURR_PART_COUNTS = 4,  // It's in the identity: C that isn't purr's own is among the game's files
};
