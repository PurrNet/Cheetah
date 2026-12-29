#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What the purr command needs from the operating system: files, folders,
// processes and paths. Paths use forward slashes, which every OS accepts.
// Strings returned are malloc'd.

// The folder purr.exe is in, and its own path.
char *sys_exe_dir(void);
char *sys_exe_path(void);

bool sys_exists(const char *path);
bool sys_is_dir(const char *path);
int64_t sys_mtime(const char *path); // 0 if it doesn't exist
// Changes whenever the file does: its size, when it was last written, finer than seconds, and when the system last saw
// it change, which stays where a program puts the last write's time back. 0 if it doesn't exist.
uint64_t sys_file_stamp(const char *path);
// The same, of a file whose version and size a listing of its folder said already (folder_entry_info)
uint64_t sys_stamp_of(uint64_t version, uint64_t size);
// When a file was last written, and the time now, in the same units, the system's own for files' times (0 if it
// doesn't exist): for telling whether a file was written since a moment sys_time gave.
uint64_t sys_file_written(const char *path);
uint64_t sys_time(void);
int64_t sys_file_size(const char *path); // -1 if it doesn't exist; current even while another program writes it
bool sys_mkdirs(const char *path);   // Creates every missing folder on the way
void sys_hide(const char *path);     // Hides a file or folder on Windows; elsewhere a leading dot does
bool sys_enter(const char *folder); // Makes it the working folder, of this whole process
bool sys_rename(const char *from, const char *to); // A folder, or a file to a name of its own
// A file in the place of one that other programs read, and that's written again and again under one name: where one
// has `to` open and Windows refuses, waits until it's let go (purr/internal/held_file.h). sys_write_file and
// sys_copy_file wait the same. sys_rename_held gives up after `wait_ms`.
bool sys_replace(const char *from, const char *to);
bool sys_rename_held(const char *from, const char *to, int wait_ms);
bool sys_remove(const char *path);
bool sys_remove_tree(const char *path); // A file, or a folder and everything in it
char *sys_read_file(const char *path, size_t *len);
bool sys_write_file(const char *path, const char *data, size_t len);
bool sys_write_text(const char *path, const char *text);
// Copies the file at `from` to `to`, replacing what's there, without holding it in memory: a big game's pack is
// over a gigabyte. False when `from` can't be read or `to` written.
bool sys_copy_file(const char *from, const char *to);

// Calls `found` with the name of every entry of `dir` (not "." or "..").
typedef void (*sys_entry_fn)(void *user, const char *name, bool is_dir);
void sys_list(const char *dir, sys_entry_fn found, void *user);

// Runs a program and waits for it. argv ends with NULL; argv[0] is a path or a
// name looked up on PATH. `cwd` may be NULL. Returns the exit code, or -1 if it
// couldn't start. With `quiet`, its output is discarded.
int sys_run(const char *const *argv, const char *cwd, bool quiet);

// From here on, what sys_run's programs print (but one told a folder, a game that's run) is given to `heard` as each
// ends, in place of being printed: a program's words among purr's own JSON (`--messages json`) would be no JSON.
void sys_set_heard(void (*heard)(const char *said));

// Starts a program without waiting for it, like sys_run. NULL if it couldn't
// start.
typedef struct sys_process sys_process;
sys_process *sys_start(const char *const *argv, const char *cwd);
// Waits up to `ms` milliseconds for it to end. True once it has, with its exit
// code in `code`; the process is freed then.
bool sys_wait(sys_process *p, int ms, int *code);
// Ends it, and frees it.
void sys_kill(sys_process *p);

// Several programs at once, as a build's compiles are. sys_start_kept starts
// one like sys_start, with what it prints and its errors kept for whoever
// waits for it rather than on the terminal, so what two of them say never
// mixes. NULL if it couldn't start.
sys_process *sys_start_kept(const char *const *argv);
// As sys_start_kept, for a program that starts others, as purr does its compilers: sys_kill ends all of them, where it
// otherwise leaves those running. On Windows they end with this program too, however it ends. Its input is empty.
sys_process *sys_start_family(const char *const *argv);
// Waits until one of the `count` programs sys_start_kept started has ended and
// says which: its exit code in `code` (-1 for one that turned out not to be
// there to run), and what it said in `said`, to free(). That process is freed.
// SYS_AT_ONCE programs at the most. -1 if the system can't wait for them.
int sys_wait_any(sys_process *const *processes, int count, int *code, char **said);
// As sys_wait_any, returning -2 when `timeout_ms` elapses before any ends (< 0 waits forever).
int sys_wait_any_timeout(sys_process *const *processes, int count, int timeout_ms, int *code, char **said);
#define SYS_AT_ONCE 64 // What Windows waits for in one call

// A joinable worker for scheduling native compiles while the calling thread generates C.
typedef struct sys_thread sys_thread;
sys_thread *sys_thread_start(void (*fn)(void *user), void *user);
void sys_thread_join(sys_thread *thread);
// A lock over what threads share, in which one can wait for what another does. sys_gate_wait opens the lock while it
// waits and has it again after; it can return for nothing, so what was waited for is asked again in a loop.
typedef struct sys_gate sys_gate;
sys_gate *sys_gate_new(void);
void sys_gate_free(sys_gate *gate);
void sys_gate_lock(sys_gate *gate);
void sys_gate_unlock(sys_gate *gate);
void sys_gate_wait(sys_gate *gate);
void sys_gate_wake(sys_gate *gate); // Every thread that waits

// How many programs are worth running at once: the machine's processors.
int sys_processors(void);

// Runs a program like sys_run, and puts what it prints (not its errors) in
// `out`, `size` bytes with the zero that ends it, cut there if it's longer.
int sys_capture(const char *const *argv, char *out, size_t size);
// The same, with its errors too, in the order it said both.
int sys_capture_all(const char *const *argv, char *out, size_t size);
// As sys_capture, in the folder `cwd` (NULL for purr's own), with `fed` as all the program reads from its input: for
// what must not stand among its arguments, which every program of the machine can read. SYS_FED_MOST bytes at the most.
int sys_capture_fed(const char *const *argv, const char *cwd, const char *fed, char *out, size_t size);
#define SYS_FED_MOST 4096 // A pipe holds as much on every system, with nobody reading it yet

uint32_t sys_pid(void);                // This process's
bool sys_process_alive(uint32_t pid); // Whether a process with that ID is running
// Takes the file at `path` (made if it isn't there) for this process alone,
// until sys_unlock or the process ends, however it ends: NULL while another
// has it. The programs purr starts don't have it.
typedef struct sys_lock sys_lock;
sys_lock *sys_lock_file(const char *path);
void sys_unlock(sys_lock *lock);

// Reads lines typed into the terminal, in the background: sys_typed_line
// returns the latest one (without its line break) once it's whole.
void sys_read_lines(void);
bool sys_typed_line(char *out, size_t size);
// What came on the input, up to `room` bytes of it as soon as there is any: 0 once it ended. For a program another one
// talks to, whose lines are as long as they like, in place of sys_read_lines.
int64_t sys_read_input(void *out, size_t room);
// What this machine is called, "" where it has no name.
char *sys_machine_name(void);
// Waits `ms` milliseconds.
void sys_sleep_ms(int ms);

// A shared library loaded into purr, a function of it by name, and letting it go. NULL where it won't load or
// hasn't the function.
void *sys_library_open(const char *path);
void (*sys_library_find(void *library, const char *name))(void);
void sys_library_close(void *library);

// Opens a page, a file or a URL, in the default browser. False if it couldn't.
bool sys_open_in_browser(const char *page);

// Finds a program on PATH (with the usual extensions on Windows).
char *sys_which(const char *name);

// curl or tar, which ship with Windows 10+, macOS and Linux. On Windows, the
// ones in System32: Git's GNU tar, if it comes first on PATH, can't unpack
// zips.
const char *sys_tool(const char *name);

const char *sys_env(const char *name); // NULL if unset or empty
void sys_set_env(const char *name, const char *value); // For the programs this one starts, too
void sys_unset_env(const char *name);
// Lets go of every file and pipe this process was started with but stdin, stdout and stderr. An editor's own ends of its
// pipes reach what it starts on Unix, which then never sees the end of its input. Before anything else is opened
void sys_close_inherited(void);
// Redirects stdout and stderr to `path` (truncated, created if needed). False if it couldn't open `path`.
bool sys_redirect_output(const char *path);
// Whether this is a run nobody watches: PURR_HIDDEN is set, to anything but
// nothing or 0 (a build server, a script). Nothing purr starts then
// shows a window, nor one of Windows' dialogs for a program that can't start
// or crashed.
bool sys_hidden(void);
int64_t sys_now_ms(void);              // Milliseconds from a fixed point, never going back
bool sys_is_terminal(void);            // Whether stdout is a terminal, not a file or a pipe

// Draws activity on a helper thread while the caller does synchronous work.
// stderr is kept in a temporary file and replayed after draw(user, true) clears
// the display. NULL leaves stderr alone (the caller can use plain feedback).
// No other stdout/line drawing may run until end; the work stays on its caller.
typedef struct sys_activity sys_activity;
sys_activity *sys_activity_begin(void (*draw)(void *user, bool done), void *user);
void sys_activity_end(sys_activity *activity);

// "a" + "/" + "b".
char *path_join(const char *a, const char *b);
// The folder part of a path: "a/b/c" -> "a/b".
char *path_dir(const char *path);
// The last part of a path: "a/b/c.purr" -> "c.purr".
const char *path_base(const char *path);
// The absolute form of a path, with forward slashes: of a file that isn't
// there yet too, which has the path it will have once it's written.
char *path_absolute(const char *path);
