// Private browser test bridge. Only the WebSocket and timer live in JS.
// The page copies one packet at a time through the exported scratch buffer.
#include "local_peer.h"
#include "trace.h"
#include "game.h"
#include "purr/platform.h"

#include <stdio.h>
#include <string.h>

static peer *client;
static uint8_t scratch[8192], pending[65536];
static size_t read_at, used;

static bool enqueue(void *context, const void *bytes, size_t size)
{
    (void)context;
    if (!size || size > sizeof scratch || size + 2 > sizeof pending - used) return false;
    pending[used++] = (uint8_t)size;
    pending[used++] = (uint8_t)(size >> 8);
    memcpy(pending + used, bytes, size);
    used += size;
    return true;
}

__attribute__((export_name("cr_web_buffer"))) uint8_t *cr_web_buffer(void)
{
    return scratch;
}

__attribute__((export_name("cr_web_start")))
int cr_web_start(uint32_t slot, uint32_t players, uint32_t seed, int adaptive, int impair,
                 uint32_t hello_size, cr_script script)
{
    if (client || used) return 0;
    client = cr_peer_open(slot, players, seed, slot == 3, impair != 0, true, adaptive != 0, script,
                          hello_size, enqueue, NULL);
    if (!client) return 0;
    const uint8_t *id = purr_game_simulation(&purr_game_api);
    for (size_t i = 0; i < 32; i++) snprintf((char *)scratch + i * 2, 3, "%02x", id[i]);
    return 1;
}

__attribute__((export_name("cr_web_receive"))) int cr_web_receive(uint32_t size, double now_ms)
{
    if (!client || size > sizeof scratch || used) return CR_FAILED;
    return cr_peer_receive(client, scratch, size, now_ms * 0.001);
}

__attribute__((export_name("cr_web_poll"))) int cr_web_poll(double now_ms)
{
    return client && !used && cr_peer_poll(client, now_ms * 0.001);
}

__attribute__((export_name("cr_web_out"))) int cr_web_out(void)
{
    if (!used) return 0;
    const size_t size = pending[read_at] | ((size_t)pending[read_at + 1] << 8);
    read_at += 2;
    memcpy(scratch, pending + read_at, size);
    read_at += size;
    if (read_at == used) read_at = used = 0;
    return (int)size;
}

__attribute__((export_name("cr_web_result"))) int cr_web_result(int left)
{
    if (!client || used) return 0;
    const int size = left ? cr_peer_departure(client, (char *)scratch, sizeof scratch)
                          : cr_peer_result(client, (char *)scratch, sizeof scratch);
    cr_peer_close(client, !size);
    client = NULL;
    return size;
}

__attribute__((export_name("cr_web_interrupted"))) uint32_t cr_web_interrupted(void)
{
    if (!client || cr_peer_result(client, (char *)scratch, sizeof scratch)) return 0;
    const uint32_t tick = cr_peer_applied(client);
    cr_peer_close(client, false);
    client = NULL;
    return tick;
}

static int frame(void *user, float seconds)
{
    (void)user;
    (void)seconds;
    return PURR_KEEP_RUNNING;
}

int main(int argc, char **argv)
{
    if (argc != 4 || strcmp(argv[1], "--frames") || strcmp(argv[2], "600") || strcmp(argv[3], "--browser"))
        return 2;
    purr_platform_open_headless(&(purr_headless_desc){.frames = CR_TICKS});
    purr_platform_run(frame, NULL);
}
