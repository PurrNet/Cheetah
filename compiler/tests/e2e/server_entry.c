#include "game.h"
#include "purr/hosting.h"

#include <stdlib.h>

static purr_start selected = {.scene = 0, .value.Arena = {.amount = 42}};

static bool start_match(void *user, const purr_hosting_request *request, purr_server_desc *match)
{
    (void)user;
    (void)request;
    match->start = &selected;
    return true;
}

static void ready(void *user, purr_hosting *host)
{
    (void)user;
    const purr_server_desc desc = {.start = &selected};
    const uint64_t a = purr_hosting_start(host, &desc);
    selected.value.Arena.amount = 7;
    const uint64_t b = purr_hosting_start(host, &desc);
    const purr_world *wa = purr_hosting_world(host, a), *wb = purr_hosting_world(host, b);
    if (!wa || !wb || a == b || wa->State.amount != 42 || wb->State.amount != 7) abort();
}

void purr_server_entry(purr_hosting_desc *host)
{
    host->start = start_match;
    host->ready = ready;
}
