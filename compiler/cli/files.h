#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Files held in memory, by name: what a build was made of (built_of.h), and what `purr edits` compares, joins and
// sends of it (edits.c).

typedef struct text { // A file's bytes, once however many builds have them, and a '\0' after them
    int refs;
    size_t size;
    uint8_t bytes[];
} text;

typedef struct file {
    char *name; // Under the folder they're of, with forward slashes
    text *is;
} file;

typedef struct files { // By name
    file *items;
    int count, room;
} files;

text *text_of(const void *bytes, size_t size);
text *text_keep(text *t);
void text_drop(text *t); // ...or of none
bool same_text(const text *a, const text *b);

file *find_file(const files *f, const char *name);           // NULL for none
void put_file(files *f, const char *name, text *is);         // In the place of the one it has. Takes `is`.
void drop_files(files *f);
files copy_files(const files *f);
bool same_files(const files *a, const files *b);

// Files as they're sent and kept: FILES_MAGIC, and compressed (purr_pack_compress) each one's name and bytes, each after
// how many they are. False for bytes that aren't pack_files', from whoever they are, or come to more than `most`.
#define FILES_MAGIC "PURREDT1"
uint8_t *pack_files(const files *f, size_t *size);
bool unpack_files(const uint8_t *bytes, size_t size, uint64_t most, files *out);
