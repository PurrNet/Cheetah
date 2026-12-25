// A dedicated server has no local player. Inspect its matches from stdin without waiting for input or sending commands.
#if !defined(__wasm__) && !defined(__ANDROID__)
#include "purr/serve.h"
#include "console_math.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <conio.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

static const purr_game *game;
static void (*previous_poll)(void *, purr_hosting *, double);
static char line[256];
static unsigned used;
static double next;
static bool done;

static void answer(purr_hosting *host)
{
    char *arg = strchr(line, ' ');
    if (arg) *arg++ = 0;
    if (!strcmp(line, "help")) puts("matches | network | inspect <match> | hash <match> | calc <expression>");
    else if (!strcmp(line, "calc")) {
        double value;
        const char *error = calculate(arg ? arg : "", &value);
        if (error) puts(error);
        else printf("%.15g\n", value);
    }
    else if (!strcmp(line, "matches") || !strcmp(line, "network")) {
        printf("%u active matches\n", purr_hosting_match_count(host));
        uint32_t slot = 0;
        uint64_t id;
        while ((id = purr_hosting_next_match(host, &slot))) {
            const purr_server *server = purr_hosting_server(host, id);
            printf("%llu  tick %u  players %u\n", (unsigned long long)id, purr_server_tick(server), purr_server_player_count(server));
        }
    } else if (arg && (!strcmp(line, "inspect") || !strcmp(line, "hash"))) {
        char *end;
        const uint64_t id = strtoull(arg, &end, 10);
        const purr_server *server = *end ? NULL : purr_hosting_server(host, id);
        if (!server) puts("No such match. Type matches to list them.");
        else printf("%llu  tick %u  players %u  hash %016llx\n", (unsigned long long)id, purr_server_tick(server),
                    purr_server_player_count(server), (unsigned long long)game->hash_world(purr_server_world(server)));
    } else puts("Type help for dedicated server commands.");
    fflush(stdout);
}

static int read_input(char *out, int room)
{
#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD type = GetFileType(in);
    if (type == FILE_TYPE_CHAR) {
        DWORD mode;
        if (!GetConsoleMode(in, &mode)) return -1;
        int n = 0;
        while (n < room && _kbhit()) {
            int c = _getch();
            if (c == 0 || c == 224) { (void)_getch(); continue; }
            if (c == '\r') { _putch('\r'); c = '\n'; }
            _putch(c);
            if (c == '\b') { _putch(' '); _putch('\b'); }
            out[n++] = (char)c;
        }
        return n;
    }
    DWORD size;
    if (type == FILE_TYPE_PIPE) {
        if (!PeekNamedPipe(in, NULL, 0, NULL, &size, NULL)) return -1;
        if (!size) return 0;
        if (size < (DWORD)room) room = (int)size;
    } else if (type != FILE_TYPE_DISK) return -1;
    return ReadFile(in, out, (DWORD)room, &size, NULL) && size ? (int)size : -1;
#else
    struct pollfd fd = {.fd = STDIN_FILENO, .events = POLLIN};
    if (poll(&fd, 1, 0) <= 0) return 0;
    if (!(fd.revents & POLLIN)) return -1;
    const int size = (int)read(STDIN_FILENO, out, (size_t)room);
    return size > 0 ? size : -1;
#endif
}

static void console_poll(void *user, purr_hosting *host, double now)
{
    if (previous_poll) previous_poll(user, host, now);
    if (done || now < next) return;
    next = now + 0.03;
    char bytes[256];
    const int n = read_input(bytes, sizeof bytes);
    if (n < 0) done = true;
    for (int i = 0; i < n; ++i) {
        if (bytes[i] == '\r') continue;
        if (bytes[i] == '\n') {
            if (used < sizeof line) {
                line[used] = 0;
                if (used) answer(host);
            } else { puts("Keep a command under 256 bytes."); fflush(stdout); }
            used = 0;
        } else if (bytes[i] == '\b' && used) --used;
        else if (used < sizeof line) line[used++] = bytes[i];
    }
}

void purr_server_console(purr_hosting_desc *host)
{
    game = host->game;
    previous_poll = host->poll;
    host->poll = console_poll;
    next = 0;
    used = 0;
    done = false;
}
#else
typedef int purr_no_server_console;
#endif
