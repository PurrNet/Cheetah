#ifndef _WIN32
#define _DEFAULT_SOURCE // lstat and readlink under strict C
#endif

#include "folders.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <wchar.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#include "file_version.h"
#include "purr/internal/held_file.h"

bool folder_ends_with(const char *name, const char *extension)
{
    const size_t n = strlen(name);
    const size_t e = strlen(extension);
    if (n <= e) return false;
#ifdef _WIN32
    return _stricmp(name + n - e, extension) == 0; // Windows names ignore case
#else
    return strcmp(name + n - e, extension) == 0;
#endif
}

// `folder` + `name` + `suffix`, malloc'd.
static char *join(const char *folder, const char *name, const char *suffix)
{
    const size_t len = strlen(folder) + strlen(name) + strlen(suffix) + 1;
    char *path = malloc(len);
    if (!path) abort();
    snprintf(path, len, "%s%s%s", folder, name, suffix);
    return path;
}

#ifdef _WIN32
// The plain calls take a file's path of up to 259 characters and a folder's of up to 247. `long_path` gives a path
// that is past where those begin, or `always`, the way the wide calls take one of any length: whole, with
// backslashes and "\\?\" in front. malloc'd. NULL for a path that is short enough, which goes as it always did, and
// for one the system can't make whole.
#define LONG_PATH_FROM 240u

static wchar_t *long_path(const char *path, const bool always)
{
    const size_t n = strlen(path);
    const bool slashes = n > 1 && (path[0] == '/' || path[0] == '\\') && (path[1] == '/' || path[1] == '\\');
    const bool whole = slashes || (n > 2 && path[1] == ':' && (path[2] == '/' || path[2] == '\\'));
    if (!always && (whole ? n : n + 1u + GetCurrentDirectoryA(0, NULL)) < LONG_PATH_FROM) return NULL;
    const UINT page = AreFileApisANSI() ? CP_ACP : CP_OEMCP; // As the plain calls read the same bytes
    const int count = MultiByteToWideChar(page, 0, path, -1, NULL, 0);
    if (count <= 0) return NULL;
    wchar_t *wide = malloc(sizeof *wide * (size_t)count);
    if (!wide) abort();
    MultiByteToWideChar(page, 0, path, -1, wide, count);
    const DWORD room = GetFullPathNameW(wide, 0, NULL, NULL); // With its end
    wchar_t *full = room ? malloc(sizeof *full * (size_t)room) : NULL;
    if (room && !full) abort();
    const DWORD got = full ? GetFullPathNameW(wide, room, full, NULL) : 0;
    free(wide);
    if (!got || got >= room) {
        free(full);
        return NULL;
    }
    // "\\?\" and "\\.\" are taken as written already; "\\server\share" is "\\?\UNC\server\share"
    const bool marked = got > 3 && full[0] == L'\\' && full[1] == L'\\' && (full[2] == L'?' || full[2] == L'.') && full[3] == L'\\';
    const bool share = !marked && got > 1 && full[0] == L'\\' && full[1] == L'\\';
    const wchar_t *front = marked ? L"" : share ? L"\\\\?\\UNC" : L"\\\\?\\";
    const wchar_t *rest = share ? full + 1 : full;
    const size_t front_count = wcslen(front), rest_count = wcslen(rest);
    wchar_t *out = malloc(sizeof *out * (front_count + rest_count + 1u));
    if (!out) abort();
    memcpy(out, front, sizeof *out * front_count);
    memcpy(out + front_count, rest, sizeof *out * (rest_count + 1u));
    free(full);
    return out;
}
#endif

FILE *folder_open(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t *wide = long_path(path, false), wide_mode[8] = {0};
    for (size_t i = 0; i < 7u && mode[i]; i++) wide_mode[i] = (wchar_t)mode[i];
    const bool reads = mode[0] == 'r' && !strchr(mode, '+');
    ULONGLONG since = 0;
    FILE *file;
    DWORD why;
    do {
        file = wide ? _wfopen(wide, wide_mode) : fopen(path, mode);
        why = file ? 0 : _doserrno;
        if (reads && why == ERROR_ACCESS_DENIED) break; // One that may not be read, however long it's waited for
    } while (!file && purr_held_again(path, wide, why, &since, PURR_HELD_MOST));
    free(wide);
    return file;
#else
    return fopen(path, mode);
#endif
}

bool folder_replace(const char *from, const char *to)
{
#ifdef _WIN32
    wchar_t *wide_from = long_path(from, false), *wide_to = long_path(to, false);
    const bool plain = !wide_from && !wide_to;
    // One of them is long: the wide call takes both
    if (!plain && !wide_from) wide_from = long_path(from, true);
    if (!plain && !wide_to) wide_to = long_path(to, true);
    ULONGLONG since = 0;
    bool moved;
    do {
        moved = plain ? MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0
                      : wide_from && wide_to && MoveFileExW(wide_from, wide_to, MOVEFILE_REPLACE_EXISTING) != 0;
    } while (!moved && (plain || (wide_from && wide_to)) && purr_held_again(to, wide_to, GetLastError(), &since, PURR_HELD_MOST));
    free(wide_from);
    free(wide_to);
    return moved;
#else
    return rename(from, to) == 0;
#endif
}

void folder_remove(const char *path)
{
#ifdef _WIN32
    wchar_t *wide = long_path(path, false);
    if (wide) {
        if (!DeleteFileW(wide)) RemoveDirectoryW(wide);
        free(wide);
    } else if (!DeleteFileA(path)) {
        RemoveDirectoryA(path);
    }
#else
    remove(path); // A file, or a folder with nothing in it
#endif
}

void folder_touch(const char *path)
{
#ifdef _WIN32
    wchar_t *wide = long_path(path, false);
    const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const HANDLE file = wide ? CreateFileW(wide, FILE_WRITE_ATTRIBUTES, share, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL)
                             : CreateFileA(path, FILE_WRITE_ATTRIBUTES, share, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(wide);
    if (file == INVALID_HANDLE_VALUE) return;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    SetFileTime(file, NULL, NULL, &now);
    CloseHandle(file);
#else
    utimensat(AT_FDCWD, path, NULL, 0);
#endif
}

// ---------------------------------------------------------------------------
// Files written only where they change (folder_output)

#define OUTPUT_PIECE (1u << 20)

static bool output_seek(FILE *f, const unsigned long long at)
{
#ifdef _WIN32
    return _fseeki64(f, (long long)at, SEEK_SET) == 0;
#else
    return fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
}

// Ends the file where what's written does: one that was longer keeps nothing past it
static bool output_cut(FILE *f, const unsigned long long size, const char *path)
{
    if (fflush(f) != 0) return false;
#ifdef _WIN32
    ULONGLONG since = 0;
    while (_chsize_s(_fileno(f), (long long)size) != 0) {
        if (!purr_held_again(path, NULL, _doserrno, &since, PURR_HELD_MOST)) return false;
    }
    return true;
#else
    (void)path;
    return ftruncate(fileno(f), (off_t)size) == 0;
#endif
}

// What's there is the same no further than `at`: written from there, in place
static bool output_differs(folder_output *o)
{
    fclose(o->old);
    o->old = NULL;
    o->out = folder_open(o->path, "r+b");
    o->cut = true;
    o->failed = !o->out || !output_seek(o->out, o->at);
    return !o->failed;
}

static bool output_start(folder_output *o, const char *path, const bool compare)
{
    *o = (folder_output){.path = path};
    o->old = compare ? folder_open(path, "rb") : NULL;
    if (o->old) {
        o->piece = malloc(OUTPUT_PIECE);
        if (!o->piece) abort();
        return true;
    }
    o->out = folder_open(path, "wb"); // None there: written whole
    o->failed = !o->out;
    return !o->failed;
}

bool folder_output_open(folder_output *o, const char *path)
{
    return output_start(o, path, true);
}

bool folder_output_write(folder_output *o, const void *data, const size_t size)
{
    if (o->failed) return false;
    const unsigned char *bytes = data;
    size_t same = 0;
    while (o->old && same < size) {
        const size_t want = size - same < OUTPUT_PIECE ? size - same : OUTPUT_PIECE;
        if (fread(o->piece, 1, want, o->old) != want || memcmp(o->piece, bytes + same, want) != 0) {
            if (!output_differs(o)) return false;
            break;
        }
        same += want;
        o->at += want;
    }
    if (same == size) return true;
    if (fwrite(bytes + same, 1, size - same, o->out) != size - same) o->failed = true;
    o->at += size - same;
    return !o->failed;
}

bool folder_output_close(folder_output *o)
{
    bool ok = !o->failed;
    if (o->old) {
        // The same as far as it went: left alone, unless there's more of it than was written
        const bool longer = fgetc(o->old) != EOF;
        fclose(o->old);
        o->old = NULL;
        if (ok && longer) {
            o->out = folder_open(o->path, "r+b");
            o->cut = true;
            ok = o->out != NULL;
        }
    }
    if (o->out) {
        if (ok && o->cut) ok = output_cut(o->out, o->at, o->path);
        if (fclose(o->out) != 0) ok = false;
        o->out = NULL;
    }
    free(o->piece);
    o->piece = NULL;
    return ok;
}

bool folder_write_kept(const char *path, const void *data, const size_t size)
{
    // One of another size isn't the same: written with nothing read
    unsigned long long had = 0;
    folder_output o;
    output_start(&o, path, folder_file_info(path, &had, NULL) && had == size);
    folder_output_write(&o, data, size);
    return folder_output_close(&o);
}

// ---------------------------------------------------------------------------
// A folder's entries, from the system or from the one look at it (folder_look_begin)

#ifndef _WIN32
static unsigned long long stat_modified(const struct stat *info)
{
#ifdef __APPLE__
    const struct timespec time = info->st_mtimespec;
#else
    const struct timespec time = info->st_mtim;
#endif
    return (unsigned long long)time.tv_sec * 1000000000u + (unsigned long long)time.tv_nsec;
}
#endif

#ifdef _WIN32
// One entry of a listing. A link to a file is told as the file it leads to, as a question of its path is.
static void tell_entry(const char *folder, const char *name, const DWORD attributes, unsigned long long size,
                       unsigned long long version, const bool ask, const folder_entry_info_fn found, void *user)
{
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return;
    const bool is_folder = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0, is_link = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    if (!is_folder && (ask || is_link)) {
        char *path = join(folder, name, "");
        unsigned long long now_size, now_version;
        if (folder_file_version(path, &now_size, &now_version)) size = now_size, version = now_version;
        free(path);
    }
    found(user, &(folder_entry_info){.name = name, .is_folder = is_folder, .is_link = is_folder && is_link,
                                     .is_file = !is_folder, .size = size, .version = version});
}
#endif

static void read_entries(const char *folder, const folder_entry_info_fn found, void *user)
{
#ifdef _WIN32
    const UINT page = AreFileApisANSI() ? CP_ACP : CP_OEMCP;
    char narrow[MAX_PATH * 4];
    // The listing that has each file's change time (file_version.h) is asked of the open folder
    wchar_t *wide_folder = long_path(folder, true);
    const HANDLE open = wide_folder ? CreateFileW(wide_folder, FILE_LIST_DIRECTORY, FILE_VERSION_SHARE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL)
                                    : INVALID_HANDLE_VALUE;
    free(wide_folder);
    if (open != INVALID_HANDLE_VALUE) {
        enum { ROOM = 1 << 16 };
        LARGE_INTEGER *block = malloc(ROOM); // Aligned as the entries are
        if (!block) abort();
        bool listed = false;
        while (GetFileInformationByHandleEx(open, listed ? FileFullDirectoryInfo : FileFullDirectoryRestartInfo, block, ROOM)) {
            listed = true;
            for (const char *at = (const char *)block;;) {
                const FILE_FULL_DIR_INFO *e = (const void *)at;
                const int n = WideCharToMultiByte(page, 0, e->FileName, (int)(e->FileNameLength / sizeof(WCHAR)), narrow, sizeof narrow - 1, NULL, NULL);
                if (n > 0) {
                    narrow[n] = '\0';
                    tell_entry(folder, narrow, e->FileAttributes, (unsigned long long)e->EndOfFile.QuadPart,
                               file_version_of((unsigned long long)e->LastWriteTime.QuadPart, (unsigned long long)e->ChangeTime.QuadPart), false, found, user);
                }
                if (!e->NextEntryOffset) break;
                at += e->NextEntryOffset;
            }
        }
        free(block);
        CloseHandle(open);
        if (listed) return; // (Every folder has "." at least)
    }
    // A file system without it: the plain listing, and each file asked by its path, so the two still say the same
    char *pattern = join(folder, "*", "");
    wchar_t *wide = long_path(pattern, true);
    free(pattern);
    WIN32_FIND_DATAW entry;
    const HANDLE search = wide ? FindFirstFileExW(wide, FindExInfoBasic, &entry, FindExSearchNameMatch, NULL, FIND_FIRST_EX_LARGE_FETCH) : INVALID_HANDLE_VALUE;
    free(wide);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (!WideCharToMultiByte(page, 0, entry.cFileName, -1, narrow, sizeof narrow, NULL, NULL)) continue;
        tell_entry(folder, narrow, entry.dwFileAttributes, 0, 0, true, found, user);
    } while (FindNextFileW(search, &entry));
    FindClose(search);
#else
    DIR *dir = opendir(folder);
    if (!dir) return;
    for (const struct dirent *entry; (entry = readdir(dir));) {
        const char *name = entry->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        char *path = join(folder, name, "");
        struct stat info;
        bool there = lstat(path, &info) == 0;
        const bool is_link = there && S_ISLNK(info.st_mode), is_file = there && S_ISREG(info.st_mode);
        if (is_link) there = stat(path, &info) == 0;
        free(path);
        found(user, &(folder_entry_info){
            .name = name, .is_folder = there && S_ISDIR(info.st_mode), .is_link = is_link, .is_file = is_file, .is_gone = !there,
            .size = there ? (unsigned long long)info.st_size : 0, .version = there ? file_version_of_stat(&info) : 0});
    }
    closedir(dir);
#endif
}

// A folder of the look: its entries in the system's order, their names its own
typedef struct look_folder {
    char *path; // From the folder looked at, ending in '/'; "" for that one
    folder_entry_info *entries;
    int count, capacity;
} look_folder;

static struct {
    int depth;
    char *names[2]; // What the folder looked at is called, ending in '/'
    look_folder *folders;
    int count, capacity;
    int *slots; // By path: a folder's place and one, 0 for none
    int slot_count;
} look;

static uint32_t look_slot(const char *path)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (; *path; path++) h = (h ^ (uint8_t)*path) * 0x100000001B3ull;
    return (uint32_t)(h ^ h >> 32) & ((uint32_t)look.slot_count - 1u);
}

static const look_folder *looked_at(const char *folder)
{
    if (!look.depth) return NULL;
    const size_t n = strlen(folder);
    for (int i = 0; i < 2; i++) {
        const size_t under = look.names[i] ? strlen(look.names[i]) : 0;
        if (!under || n < under || memcmp(folder, look.names[i], under) != 0) continue;
        for (uint32_t at = look_slot(folder + under); look.slots[at]; at = (at + 1u) & ((uint32_t)look.slot_count - 1u)) {
            const look_folder *f = &look.folders[look.slots[at] - 1];
            if (strcmp(f->path, folder + under) == 0) return f;
        }
    }
    return NULL; // Not in it, a hidden folder of it, or behind a link: the system's
}

static void look_entry(void *user, const folder_entry_info *entry)
{
    look_folder *f = user;
    if (f->count == f->capacity) {
        f->capacity = f->capacity ? f->capacity * 2 : 16;
        f->entries = realloc(f->entries, sizeof *f->entries * (size_t)f->capacity);
        if (!f->entries) abort();
    }
    f->entries[f->count] = *entry;
    f->entries[f->count++].name = join(entry->name, "", "");
}

static void look_add(char *path)
{
    if (look.count == look.capacity) {
        look.capacity = look.capacity ? look.capacity * 2 : 64;
        look.folders = realloc(look.folders, sizeof *look.folders * (size_t)look.capacity);
        if (!look.folders) abort();
    }
    look.folders[look.count++] = (look_folder){.path = path};
}

void folder_look_begin(const char *folder, const char *also)
{
    if (look.depth++) return;
    look.names[0] = join(folder, "", "");
    look.names[1] = also ? join(also, "", "") : NULL;
    look_add(join("", "", ""));
    for (int i = 0; i < look.count; i++) {
        look_folder f = look.folders[i];
        char *path = join(folder, f.path, "");
        read_entries(path, look_entry, &f);
        free(path);
        look.folders[i] = f;
        for (int k = 0; k < f.count; k++) {
            const folder_entry_info *entry = &f.entries[k];
            if (entry->is_folder && !entry->is_link && entry->name[0] != '.') look_add(join(f.path, entry->name, "/"));
        }
    }
    look.slot_count = 64;
    while (look.slot_count < look.count * 2) look.slot_count *= 2;
    look.slots = calloc((size_t)look.slot_count, sizeof *look.slots);
    if (!look.slots) abort();
    for (int i = 0; i < look.count; i++) {
        uint32_t at = look_slot(look.folders[i].path);
        while (look.slots[at]) at = (at + 1u) & ((uint32_t)look.slot_count - 1u);
        look.slots[at] = i + 1;
    }
}

void folder_look_end(void)
{
    if (!look.depth || --look.depth) return;
    for (int i = 0; i < look.count; i++) {
        for (int k = 0; k < look.folders[i].count; k++) free((char *)look.folders[i].entries[k].name);
        free(look.folders[i].entries);
        free(look.folders[i].path);
    }
    free(look.folders);
    free(look.slots);
    free(look.names[0]);
    free(look.names[1]);
    memset(&look, 0, sizeof look);
}

void folder_entries(const char *folder, const folder_entry_info_fn found, void *user)
{
    const look_folder *f = looked_at(folder);
    if (!f) read_entries(folder, found, user);
    else for (int i = 0; i < f->count; i++) found(user, &f->entries[i]);
}

bool folder_has_file(const char *folder, const char *name)
{
    const look_folder *f = looked_at(folder);
    for (int i = 0; f && i < f->count; i++) {
#ifdef _WIN32
        if (!f->entries[i].is_folder && _stricmp(f->entries[i].name, name) == 0) return true;
#else
        if (!f->entries[i].is_folder && !f->entries[i].is_gone && strcmp(f->entries[i].name, name) == 0) return true;
#endif
    }
    if (f) return false;
    char *path = join(folder, name, "");
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesA(path);
    const bool there = attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat info;
    const bool there = stat(path, &info) == 0 && S_ISREG(info.st_mode);
#endif
    free(path);
    return there;
}

// ---------------------------------------------------------------------------
// Files by their extension

typedef struct finding {
    const char *folder, *extension;
    folder_file_fn found;
    void *user;
    bool own;
} finding;

static void find(const finding *f);

static void find_entry(void *user, const folder_entry_info *entry)
{
    const finding *f = user;
    if (entry->is_folder) {
        if (entry->is_link || entry->name[0] == '.') return; // A hidden folder, like .purr/, .build/ and .git/
        finding sub = *f;
        char *path = join(f->folder, entry->name, "/");
        sub.folder = path;
        // One with a purr.packages is a game or a package of its own
        if (!f->own || !folder_has_file(path, "purr.packages")) find(&sub);
        free(path);
    } else if (entry->is_file && folder_ends_with(entry->name, f->extension)) {
        char *path = join(f->folder, entry->name, "");
        f->found(f->user, path);
        free(path);
    }
}

static void find(const finding *f)
{
    folder_entries(f->folder, find_entry, (void *)f);
}

void folder_find(const char *folder, const char *extension, const folder_file_fn found, void *user)
{
    find(&(finding){folder, extension, found, user, false});
}

void folder_find_own(const char *folder, const char *extension, const folder_file_fn found, void *user)
{
    find(&(finding){folder, extension, found, user, true});
}

char *folder_of_program(void)
{
    char path[4096] = "";
#ifdef _WIN32
    const DWORD n = GetModuleFileNameA(NULL, path, sizeof path);
    if (n == 0 || n == sizeof path) return NULL;
#elif defined(__APPLE__)
    uint32_t size = sizeof path;
    if (_NSGetExecutablePath(path, &size) != 0) return NULL;
#else
    const ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
    if (n <= 0) return NULL;
    path[n] = '\0';
#endif
    char *slash = NULL;
    for (char *p = path; *p; p++) {
        if (*p == '\\') *p = '/';
        if (*p == '/') slash = p;
    }
    if (!slash) return NULL;
    slash[1] = '\0';
    return join(path, "", "");
}

// ---------------------------------------------------------------------------
// Assets: every file, by size, and a folder's entries

typedef struct finding_files {
    const char *folder;
    folder_enter_fn enter;
    folder_sized_fn found;
    void *user;
} finding_files;

static void find_files_entry(void *user, const folder_entry_info *entry)
{
    const finding_files *f = user;
    if (entry->name[0] == '.' || (entry->is_folder && entry->is_link)) return; // Hidden folders and files
    if (entry->is_folder) {
        finding_files sub = *f;
        char *path = join(f->folder, entry->name, "/");
        sub.folder = path;
        if (!f->enter || f->enter(f->user, path)) folder_entries(path, find_files_entry, &sub);
        free(path);
    } else if (entry->is_file) {
        char *path = join(f->folder, entry->name, "");
        f->found(f->user, path, entry->size);
        free(path);
    }
}

void folder_find_files(const char *folder, const folder_sized_fn found, void *user)
{
    folder_entries(folder, find_files_entry, &(finding_files){folder, NULL, found, user});
}

void folder_find_files_in(const char *folder, const folder_enter_fn enter, const folder_sized_fn found, void *user)
{
    folder_entries(folder, find_files_entry, &(finding_files){folder, enter, found, user});
}

typedef struct listing {
    folder_entry_fn found;
    void *user;
} listing;

static void list_entry(void *user, const folder_entry_info *entry)
{
    const listing *l = user;
    if (entry->name[0] != '.' && !entry->is_gone) l->found(l->user, entry->name, entry->is_folder);
}

void folder_list(const char *folder, const folder_entry_fn found, void *user)
{
    folder_entries(folder, list_entry, &(listing){found, user});
}

bool folder_file_info(const char *path, unsigned long long *size, unsigned long long *modified)
{
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA info;
    wchar_t *wide = long_path(path, false);
    const bool there = wide ? GetFileAttributesExW(wide, GetFileExInfoStandard, &info) != 0
                            : GetFileAttributesExA(path, GetFileExInfoStandard, &info) != 0;
    free(wide);
    if (!there || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    if (size) *size = ((unsigned long long)info.nFileSizeHigh << 32) | info.nFileSizeLow;
    if (modified) *modified = ((unsigned long long)info.ftLastWriteTime.dwHighDateTime << 32) | info.ftLastWriteTime.dwLowDateTime;
    return true;
#else
    struct stat info;
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode)) return false;
    if (size) *size = (unsigned long long)info.st_size;
    if (modified) *modified = stat_modified(&info);
    return true;
#endif
}

bool folder_file_version(const char *path, unsigned long long *size, unsigned long long *version)
{
#ifdef _WIN32
    wchar_t *wide = long_path(path, false);
    const HANDLE file = wide ? CreateFileW(wide, FILE_READ_ATTRIBUTES, FILE_VERSION_SHARE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL)
                             : CreateFileA(path, FILE_READ_ATTRIBUTES, FILE_VERSION_SHARE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(wide);
    if (file == INVALID_HANDLE_VALUE) return false;
    unsigned long long now_size = 0, now = 0;
    bool is_folder = false;
    const bool told = file_version_ask(file, &now_size, &now, &is_folder) && !is_folder;
    CloseHandle(file);
    if (!told) return false;
#else
    struct stat info;
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode)) return false;
    const unsigned long long now_size = (unsigned long long)info.st_size, now = file_version_of_stat(&info);
#endif
    if (size) *size = now_size;
    if (version) *version = now;
    return true;
}

#ifdef _WIN32
// One folder, whose parent is there
static void make_one(const char *path)
{
    wchar_t *wide = long_path(path, false);
    if (wide) CreateDirectoryW(wide, NULL);
    else CreateDirectoryA(path, NULL);
    free(wide);
}
#endif

bool folder_make(const char *path)
{
    char *copy = malloc(strlen(path) + 1);
    if (!copy) abort();
    strcpy(copy, path);
    for (char *p = copy + 1; *p; p++) {
        if (*p != '/' && *p != '\\') continue;
        *p = '\0';
#ifdef _WIN32
        make_one(copy);
#else
        mkdir(copy, 0777);
#endif
        *p = '/';
    }
#ifdef _WIN32
    make_one(copy);
    wchar_t *wide = long_path(copy, false);
    const DWORD attributes = wide ? GetFileAttributesW(wide) : GetFileAttributesA(copy);
    free(wide);
    const bool made = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    mkdir(copy, 0777);
    struct stat st;
    const bool made = stat(copy, &st) == 0 && S_ISDIR(st.st_mode);
#endif
    free(copy);
    return made;
}

bool folder_current(char *out, const size_t size)
{
#ifdef _WIN32
    const DWORD n = GetCurrentDirectoryA((DWORD)size, out);
    if (!n || n >= size) return false;
#else
    if (!getcwd(out, size)) return false;
#endif
    for (char *c = out; *c; c++) {
        if (*c == '\\') *c = '/';
    }
    const size_t len = strlen(out);
    if (len > 1 && out[len - 1] == '/') out[len - 1] = '\0';
    return true;
}
