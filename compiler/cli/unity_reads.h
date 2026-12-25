#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// What reading a Unity project (unity_assets.c, unity_mapping.c) takes from the disk: every file, listing and question
// goes through here, and those files can't name sys.h's own (DISK_READS_ONLY). While notes are taken, each is written
// down with what it was, so a later build knows whether the same project would read the same without reading it
// (unity_kept.inc).
//
// Notes are of one thread, the one that began them. A reader on another thread takes files that were noted before it
// started, with disk_read_noted and disk_open_noted.

typedef void (*disk_found_fn)(void *user, const char *path);
typedef void (*disk_found_multi_fn)(void *user, const char *path, int extension, uint64_t stamp);

// Every file under `dir` ending in `extension`, as Unity has them: not in folders or files it hides (".name", "name~"),
// each folder's in name order. Noted: which files there are.
void disk_find(const char *dir, const char *extension, disk_found_fn found, void *user);

// The same for one of `extensions`, with its place among them and its stamp (sys_file_stamp). Noted: which files there
// are and each one's stamp, so none of them needs a note of its own.
void disk_find_multi(const char *dir, const char *const *extensions, int count, disk_found_multi_fn found, void *user);

// From here to disk_walk_end, `dir`'s metas, prefabs, scenes, .asset and .inputactions files are those of one walk of it: finding them
// again, and stamping them, touches no disk. Can be begun again inside itself, for the same folder.
void disk_walk_begin(const char *dir);
void disk_walk_end(void);

// As sys.h's functions of the same names. Noted: the file's stamp, before it is read.
char *disk_read(const char *path, size_t *size);
FILE *disk_open(const char *path);
int64_t disk_mtime(const char *path);
int64_t disk_size(const char *path);
uint64_t disk_stamp(const char *path); // sys_file_stamp's
void disk_note(const char *path); // The note alone

// ...of a file already noted, from any thread
char *disk_read_noted(const char *path, size_t *size);
FILE *disk_open_noted(const char *path);

// Noted: whether it's there
bool disk_exists(const char *path);
bool disk_is_dir(const char *path);

// Where a file of a package Unity fetched is now, for a path in a folder of the package that is gone
// (.../Library/PackageCache/<package>@<hash>/...: another version is in a folder of another hash). NULL for a file that
// is in none. To free. Noted: that it's there.
char *disk_package_now(const char *path);

// The facts of the game's C# (<assembly>.identities.json). Noted: what the file says, except the source lines of what
// it names ("line", "lines"), which move with every edit above them and only an error or a warning's text can hold.
char *disk_read_facts(const char *path, size_t *size);

// Whether a file under `dir` ending in `extension` has one of `words` (to a NULL). Noted: the answer.
bool disk_says(const char *dir, const char *extension, const char *const *words);

// A file noted was written again, with what this read made of it: its note is of what it is now
void disk_written(const char *path);

void disk_notes_begin(void);
// The notes since, as text, and none are taken any more. NULL where they can't be told later: a file that's there
// didn't read (another program held it). To free.
char *disk_notes_end(size_t *size);
// Whether everything in `notes` is as it was
bool disk_notes_same(const char *notes, size_t size);

// After a file's includes: what it reads from here on goes through the functions above
#define DISK_READS_ONLY                                                                                                \
    _Pragma("GCC poison sys_read_file sys_exists sys_is_dir sys_mtime sys_file_size sys_file_stamp sys_list")          \
    _Pragma("GCC poison folder_entries sys_file_written fopen folder_find folder_find_own folder_find_files")
