#pragma once

#include "ast.h"

// After checking, retain assets referenced anywhere in emitted Purr code,
// or defaults. This changes only the pack's declaration list, in its
// original order. Callers opt in only when C cannot refer to otherwise unused
// assets; checking and editor/debug behavior remain unchanged.
void program_strip_unused_assets(program *prog);
// Closed server builds: simulation roots, followed through checked helpers and
// defaults. Uncalled local code remains compilable but does not load its assets.
void program_strip_server_assets(program *prog);
// Build code's program (build_code.c): what its roots' code reaches. An asset it doesn't reach is left out of
// its pack, declared by codegen as a server's are (decl.server_asset).
void program_strip_build_assets(program *prog);
// Canonical checked simulation graph; independent of source paths and local code: the game's part of the simulation
// identity (its simulated code, scenes and settings), which codegen.c's simulation_identity puts beside purr's.
// Returns whether the simulation reads assets (watched edits need regeneration).
bool program_simulation_id(const program *prog, uint8_t out[32], bool conservative_assets);
// ...and the two parts of it a refused join tells apart (purr/simulation_parts.h): `code`, all of it but its assets'
// content, and `assets`, that content (the bytes of each asset's files, and what build code made)
bool program_simulation_digests(const program *prog, uint8_t out[32], bool conservative_assets, uint8_t code[32],
                                uint8_t assets[32]);
// Build code (build_code.c): the canonical graph of what makes `root`'s value (an asset or a constant build code
// makes), its code and everything that reads, its files' contents included, hashed: what it made is the same while
// this is. *reads gets the other assets and constants build code makes that it reads (arena memory), which run first.
void program_build_key(const program *prog, const decl *root, uint8_t out[32], const decl ***reads, int *read_count);
// What the game's code says of a constant's value, `e`, a number: the same in another build of the game while it says the same,
// whatever else changed (objects_constants.inc). `made`: the function the match makes it with, or NULL.
uint64_t program_value_said(const program *prog, const expr *e, const decl *made);
