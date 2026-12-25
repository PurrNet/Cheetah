#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/list.h"
#include "purr/text.h"

// Local file operations. The host supplies a provider; the engine only
// converts its bytes to Purr's scratch values. A provider outlives the local
// state that uses it, including hot reloads. No provider data is match state.
typedef enum purr_io_error {
    PURR_IO_NONE = 0,
    PURR_IO_NOT_FOUND = 1,
    PURR_IO_ALREADY_EXISTS = 2,
    PURR_IO_ACCESS_DENIED = 3,
    PURR_IO_INVALID_PATH = 4,
    PURR_IO_NOT_DIRECTORY = 5,
    PURR_IO_DIRECTORY_NOT_EMPTY = 6,
    PURR_IO_OUT_OF_SPACE = 7,
    PURR_IO_STORAGE_UNAVAILABLE = 8,
    PURR_IO_INVALID_DATA = 9,
    PURR_IO_FAILED = 10,
    PURR_IO_TIMED_OUT = 11, // A request's own time limit passed with no whole answer
} purr_io_error;

typedef void (*purr_io_entry_fn)(void *user, const char *path);

typedef struct purr_io {
    void *user;
    const char *persistent_data_path;
    const char *temporary_cache_path;
    bool (*exists)(void *user, const char *path, bool directory);
    purr_io_error (*create)(void *user, const char *path, bool directory);
    // The provider allocates read bytes with malloc (or purr_alloc); the
    // wrapper frees them. Empty files may return NULL and size zero.
    purr_io_error (*read)(void *user, const char *path, uint8_t **data, uint32_t *size);
    purr_io_error (*write)(void *user, const char *path, const uint8_t *data, uint32_t size, bool append);
    purr_io_error (*copy)(void *user, const char *source, const char *destination, bool overwrite);
    purr_io_error (*move)(void *user, const char *source, const char *destination, bool overwrite, bool directory);
    purr_io_error (*remove)(void *user, const char *path, bool directory, bool recursive);
    purr_io_error (*list)(void *user, const char *path, bool directories, bool recursive, purr_io_entry_fn entry,
                          void *entry_user);
    uint32_t (*flush_begin)(void *user);
    // false while pending; true consumes a terminal result and writes its
    // error (NONE on success). forget releases a canceled ticket.
    bool (*flush_poll)(void *user, uint32_t ticket, purr_io_error *error);
    void (*flush_forget)(void *user, uint32_t ticket);
    // Web.Fetch: an HTTP GET of `url` (http:// or https://, checked before
    // this is called), which goes on by itself. begin gives a ticket (never
    // 0). poll is false while it's going; true consumes it, with its error, or
    // NONE and the body, allocated with malloc (or purr_alloc), which the
    // wrapper frees (NULL and 0 for an empty one). A body past
    // PURR_FETCH_LIMIT bytes is PURR_IO_FAILED, read no further. forget
    // releases a ticket nobody will poll again, stopping what it can.
    uint32_t (*fetch_begin)(void *user, const char *url);
    bool (*fetch_poll)(void *user, uint32_t ticket, purr_io_error *error, uint8_t **data, uint32_t *size);
    void (*fetch_forget)(void *user, uint32_t ticket);
    // Web.Request's Send: any method, with headers and a body, and an answer
    // of any status is its result. `method` is capitals; `headers` is a line
    // each, "Name: value\r\n", checked before this is called (names are
    // tokens, values printable ASCII, and none of them is the connection's
    // own); `body` is `size` bytes, read before begin returns. Tickets are as
    // a fetch's, which fetch_forget lets go, and never PURR_REQUEST_INVALID either. poll is false while
    // it's going; true consumes it, with its error, or NONE, the answer's
    // status and its body, allocated as a fetch's and under the same limit.
    // Redirects are followed as a browser's fetch follows them. `timeout` is
    // the seconds the whole of it may take, from begin to the answer's last
    // byte, redirects among them, by a clock that never steps back: 0 for no
    // limit, and never negative or more than PURR_REQUEST_TIMEOUT_MOST. Past
    // it, poll gives PURR_IO_TIMED_OUT and no answer, and the provider stops
    // and frees what the request held.
    uint32_t (*request_begin)(void *user, const char *method, const char *url, const char *headers, const uint8_t *body,
                              uint32_t size, float timeout);
    bool (*request_poll)(void *user, uint32_t ticket, purr_io_error *error, int32_t *status, uint8_t **data, uint32_t *size);
    // A thread of the provider's own for work that calls the provider and shouldn't hold up its caller (the
    // server's store: purr/storage.h), or NULL where it has none: that work is then the caller's, where it is.
    // post queues work(context) to run on that thread after everything posted before it, and returns at once:
    // false where it can't be queued, and the caller does it itself. settle returns once the work posted with
    // `context` has returned (at once where none is queued or running), and with NULL once everything posted before
    // it has: a caller waits for its own work, not for what others posted after it. A provider with post has settle,
    // and its other calls may be made on that thread while other threads make theirs.
    bool (*post)(void *user, void (*work)(void *context), void *context);
    void (*settle)(void *user, const void *context);
} purr_io;

// The most a fetched body may be: a hostile server can't fill memory.
#define PURR_FETCH_LIMIT (64u << 20)
// The ticket purr_web_fetch_begin gives for a URL that isn't one (no
// http:// or https://, or not text): polling it is PURR_IO_INVALID_PATH at
// once, and no provider is asked. Providers never give it.
#define PURR_FETCH_INVALID_URL 0xFFFFFFFFu
// The ticket purr_web_request_begin gives for a request that can't be sent as
// it's written (a method that's no word or one a page can't send, a header
// that's no "Name: value", a body past PURR_FETCH_LIMIT): polling it is
// PURR_IO_INVALID_DATA at once. Providers never give it.
#define PURR_REQUEST_INVALID 0xFFFFFFFEu
// The longest a request's time limit is, in seconds: a longer one is this long.
#define PURR_REQUEST_TIMEOUT_MOST 1000000.0f

typedef struct purr_io_void_result {
    purr_io_error error;
    bool ok;
} purr_io_void_result;

typedef struct purr_io_text_result {
    purr_str value;
    purr_io_error error;
    bool ok;
} purr_io_text_result;

typedef struct purr_io_list_result {
    purr_list value;
    purr_io_error error;
    bool ok;
} purr_io_list_result;

// The engine's own folder in the persistent root, "<persistent>/Purr": the
// server's store keeps its files there (PURR_STORAGE_FOLDER, purr/storage.h).
// The game's File and Directory calls below refuse it with
// PURR_IO_ACCESS_DENIED: any path in it (the folder itself too), and a
// directory it's in for Directory.Move and Directory.Delete. Exists is false
// for a path in it, and a listing leaves out what's in it (the folder's own
// name stays). Providers don't refuse it: the store calls them directly.
#define PURR_IO_ENGINE_FOLDER "Purr"
// Whether `path`, as the game's calls take it (relative to the persistent
// root, or absolute), is in the engine's folder, or with `or_above` also the
// folder or one it's in. Lexical, as the strictest system reads a path: '\'
// and '/' both separate, "." and empty parts are dropped, ".." takes the part
// before it off, "\\?\" and "\\.\" prefixes are dropped, a part ends at a ':'
// (an NTFS stream's) and without trailing dots and spaces (as Windows names a
// file), and letters are compared without case, on every system alike.
bool purr_io_engine_path(const purr_io *io, purr_str path, bool or_above);

bool purr_file_exists(const purr_io *io, purr_str path);
purr_io_void_result purr_file_create(const purr_io *io, purr_str path);
purr_io_text_result purr_file_read_all_text(const purr_io *io, purr_str path);
purr_io_void_result purr_file_write_all_text(const purr_io *io, purr_str path, purr_str text);
purr_io_void_result purr_file_append_all_text(const purr_io *io, purr_str path, purr_str text);
purr_io_list_result purr_file_read_all_bytes(const purr_io *io, purr_str path);
purr_io_void_result purr_file_write_all_bytes(const purr_io *io, purr_str path, purr_list bytes);
purr_io_void_result purr_file_copy(const purr_io *io, purr_str source, purr_str destination, bool overwrite);
purr_io_void_result purr_file_move(const purr_io *io, purr_str source, purr_str destination, bool overwrite);
purr_io_void_result purr_file_delete(const purr_io *io, purr_str path);

bool purr_directory_exists(const purr_io *io, purr_str path);
purr_io_void_result purr_directory_create_directory(const purr_io *io, purr_str path);
purr_io_list_result purr_directory_get_files(const purr_io *io, purr_str path, bool recursive);
purr_io_list_result purr_directory_get_directories(const purr_io *io, purr_str path, bool recursive);
purr_io_void_result purr_directory_move(const purr_io *io, purr_str source, purr_str destination);
purr_io_void_result purr_directory_delete(const purr_io *io, purr_str path, bool recursive);

purr_str purr_path_combine(purr_str a, purr_str b);
purr_str purr_path_get_file_name(purr_str path);
purr_str purr_path_get_directory_name(purr_str path);
purr_str purr_path_get_extension(purr_str path);
purr_str purr_application_persistent_data_path(const purr_io *io);
purr_str purr_application_temporary_cache_path(const purr_io *io);

uint32_t purr_storage_flush_begin(const purr_io *io);
bool purr_storage_flush_poll(const purr_io *io, uint32_t ticket, purr_io_error *error);
void purr_storage_flush_forget(const purr_io *io, uint32_t ticket);

// await Web.Fetch(url), a local task's: begin starts it (0 with no provider,
// which polls as PURR_IO_FAILED), poll is false while it's going and true once
// it's done, with the body as a List<byte> in the scratch area (`value`, when
// `ok`), and forget lets a ticket go that won't be polled again.
uint32_t purr_web_fetch_begin(const purr_io *io, purr_str url);
bool purr_web_fetch_poll(const purr_io *io, uint32_t ticket, purr_io_list_result *result);
void purr_web_fetch_forget(const purr_io *io, uint32_t ticket);

// await request.Send(), a local task's: a WebRequest's url, method, headers
// (a line each, "Name: value\n", as SetHeader writes them) and body. begin
// is as a fetch's, and its ticket is one: purr_web_fetch_forget lets it go.
// poll gives the answer once there is one,
// whatever its status: its status and its body, a List<byte> in the scratch
// area. `ok` is false only when no answer came: PURR_IO_INVALID_PATH for a
// URL that isn't one, PURR_IO_INVALID_DATA for a request that can't be sent
// as written, PURR_IO_TIMED_OUT when its `timeout` passed first, and
// PURR_IO_FAILED for the rest. `timeout` is the request's own, in seconds
// (SetTimeout): 0 or less, or no number, is no limit.
typedef struct purr_web_answer {
    purr_list body;
    int32_t status;
    purr_io_error error;
    bool ok;
} purr_web_answer;

uint32_t purr_web_request_begin(const purr_io *io, purr_str url, purr_str method, purr_str headers, purr_list body,
                                float timeout);
bool purr_web_request_poll(const purr_io *io, uint32_t ticket, purr_web_answer *answer);
