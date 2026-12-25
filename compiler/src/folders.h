#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

// Files on disk, kept apart so the server doesn't see windows.h.

typedef void (*folder_file_fn)(void *user, const char *path);

// Calls `found` with every file in `folder` (a path ending in '/') and its
// subfolders whose name ends with `extension`, such as ".purr". Paths are the
// folder followed by forward slashes. Links to other folders aren't followed,
// and hidden folders (a name starting with '.', so .purr/, .build/ and .git/)
// aren't looked in: what purr makes is no part of a game.
void folder_find(const char *folder, const char *extension, folder_file_fn found, void *user);

// Like folder_find, but leaves out subfolders that hold a purr.packages file:
// each is a game or a package of its own (see packages.h).
void folder_find_own(const char *folder, const char *extension, folder_file_fn found, void *user);
// Whether a file's name ends in `extension`, as both compare them: on Windows whatever the case of its letters.
bool folder_ends_with(const char *name, const char *extension);

// The folder this program is in, with forward slashes and ending in '/'.
// malloc'd; NULL if the OS won't say.
char *folder_of_program(void);

// Every file in `folder` (ending in '/') and its subfolders, with its size, but
// for hidden files and folders (a name starting with '.', so .purr/, .build/
// and .git/): what purr makes is no part of a game.
// Paths are the folder followed by forward slashes.
typedef void (*folder_sized_fn)(void *user, const char *path, unsigned long long size);
void folder_find_files(const char *folder, folder_sized_fn found, void *user);

// Like folder_find_files, but only goes into the subfolders `enter` says to,
// each given as its path ending in '/': for whoever knows where the files it
// wants can be, so that nothing else is walked.
typedef bool (*folder_enter_fn)(void *user, const char *folder);
void folder_find_files_in(const char *folder, folder_enter_fn enter, folder_sized_fn found, void *user);

// What's in `folder` itself (ending in '/'): each entry's name, and whether
// it's a folder. Hidden entries (a name starting with '.') are left out.
typedef void (*folder_entry_fn)(void *user, const char *name, bool is_folder);
void folder_list(const char *folder, folder_entry_fn found, void *user);

// What's in `folder` itself (ending in '/'), all of it, as the system's listing of it has each
typedef struct folder_entry_info {
    const char *name;  // While it's told
    bool is_folder;    // ...or a link to one
    bool is_link;      // Behind a link, or a junction: never gone into by the calls here
    bool is_file;      // One of its own; on Windows, a link to one too
    bool is_gone;      // A link to nothing
    unsigned long long size, version; // A file's, as folder_file_version says them
} folder_entry_info;
typedef void (*folder_entry_info_fn)(void *user, const folder_entry_info *entry);
void folder_entries(const char *folder, folder_entry_info_fn found, void *user);

// Whether `folder` itself (ending in '/') has a file called `name`.
bool folder_has_file(const char *folder, const char *name);

// One look at `folder` (ending in '/') and its subfolders: what the calls above are asked of it until folder_look_end
// is answered from one listing, made now. For a run that takes the folder as it is at one time, and whose steps each
// ask what's there: Unity's Assets has tens of thousands of files, and a listing of it is a tenth of a second.
// `also`: another name of the same folder, or NULL; a folder asked of by a third is listed as it always is. Looks
// nest, and the first one's stands. Begun and ended with no other thread asking.
void folder_look_begin(const char *folder, const char *also);
void folder_look_end(void);

// Whether a file is at `path`, how big it is, and when it was last written
// (a number that changes when it is, retaining the system's last-write precision).
bool folder_file_info(const char *path, unsigned long long *size, unsigned long long *modified);

// The same, for telling whether a file is still the one it was: `version` is another number after anything is done to
// it, also where a tool then put its last-write time back. Not a time (file_version.h).
bool folder_file_version(const char *path, unsigned long long *size, unsigned long long *version);

// Makes the folder at `path`, and every missing one on the way. True when
// it's there afterwards.
bool folder_make(const char *path);

// A file whose path can be longer than the system's plain calls take, which
// on Windows is 259 characters: what purr keeps for a game is a hundred
// characters below the game's own folder, so a game in a deep folder is past
// that with nothing of its own being long. folder_open is fopen;
// folder_replace puts the file at `from` where `to` is, in place of what's
// there; both wait for a file another program has open for a moment, which
// Windows neither writes nor replaces (purr/internal/held_file.h);
// folder_remove deletes a file, or a folder with nothing in it;
// folder_touch sets a file's last-write time to now. folder_file_info,
// folder_make and folder_list take such paths too.
FILE *folder_open(const char *path, const char *mode);
bool folder_replace(const char *from, const char *to);
void folder_remove(const char *path);
void folder_touch(const char *path);

// A file written only where it changes: what's at `path` is read beside what's written and left alone, its time and
// all, when it comes out the same bytes. A build that goes by times then sees it hasn't changed (Ninja's restat
// stops there), and nothing made from it is made again. From the first piece that differs, the file is written in
// place, and cut to its new end. Nothing is held but a piece of what's there: a big game's C, written a few
// megabytes at a time, isn't kept whole to be compared. Every call says false once anything couldn't be read or
// written; close then leaves a file that's no build's, as a write cut short always did.
typedef struct folder_output {
    const char *path;
    FILE *old;              // What's there, read as far as it's been the same; NULL once it isn't, or with none
    FILE *out;              // Written from where it differs
    unsigned char *piece;   // What's read of `old` to compare
    unsigned long long at;  // How much has been written
    bool cut, failed;
} folder_output;
bool folder_output_open(folder_output *o, const char *path);
bool folder_output_write(folder_output *o, const void *data, size_t size);
bool folder_output_close(folder_output *o);
// The three, for bytes that are all at hand
bool folder_write_kept(const char *path, const void *data, size_t size);

// The folder this program runs in, with forward slashes and no slash at the
// end, into `out`. False when the system won't say.
bool folder_current(char *out, size_t size);
