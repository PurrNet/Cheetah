#include "purr/network.h"

#include <stdio.h>
#include <string.h>

#include "purr/session.h"

static purr_network registered;
static bool has_registered;

void purr_network_set(const purr_network *network)
{
    has_registered = network != NULL;
    registered = network ? *network : (purr_network){0};
}

const purr_network *purr_network_get(void)
{
    return has_registered ? &registered : NULL;
}

// Whether a session can go on the transport a network made: it has to carry datagrams, and ones as long as a
// session's shortest (PURR_NET_MTU_LEAST). One that doesn't is said, as nothing else would be: the match just
// wouldn't open.
static bool carries(const purr_transport *made)
{
    if (!made->send || !made->receive) return false;
    if (made->datagram && made->datagram < PURR_NET_MTU_LEAST) {
        fprintf(stderr,
                "purr: the game's network carries datagrams of at most %u bytes, but a match needs %u. Set "
                "purr_transport.datagram to the largest one it can send (0 for %u or more), or split and join "
                "datagrams in the network's own code\n",
                (unsigned)made->datagram, (unsigned)PURR_NET_MTU_LEAST, (unsigned)PURR_NET_MTU);
        return false;
    }
    return true;
}

bool purr_network_match_host(purr_network_match *m, const purr_network *network, purr_transport *out)
{
    *m = (purr_network_match){0};
    purr_transport made = {0};
    if (!network->host || !network->host(network->self, &made)) return false;
    // A transport that can't carry a session's datagrams is none
    if (!carries(&made)) {
        if (made.close) made.close(made.self);
        return false;
    }
    *out = made;
    m->network = *network;
    m->on = true;
    return true;
}

bool purr_network_match_join(purr_network_match *m, const purr_network *network, const char *address,
                             purr_transport *out, purr_address *server)
{
    *m = (purr_network_match){0};
    purr_transport made = {0};
    purr_address at = {0};
    if (!network->join || !network->join(network->self, address, &made, &at)) return false;
    if (!carries(&made)) {
        if (made.close) made.close(made.self);
        return false;
    }
    at.kind = PURR_ADDRESS_NETWORK;
    *out = made;
    *server = at;
    m->network = *network;
    m->on = true;
    return true;
}

void purr_network_match_leave(purr_network_match *m)
{
    *m = (purr_network_match){0};
}

void purr_network_match_update(const purr_network_match *m, const purr_network *now)
{
    if (now && now->update) now->update(now->self);
    // A match stays on the network it was opened on, which still has callbacks to run
    const purr_network *own = &m->network;
    if (m->on && own->update && !(now && now->update == own->update && now->self == own->self)) own->update(own->self);
}

// What `place` wrote, if it's a place: letters and digits, with their NUL.
static bool place_of(const purr_network *network, char out[PURR_NETWORK_PLACE_BYTES])
{
    char said[PURR_NETWORK_PLACE_BYTES + 1u] = {0};
    out[0] = '\0';
    if (!network->place || !network->migrate || !network->migrated) return false;
    network->place(network->self, said, PURR_NETWORK_PLACE_BYTES);
    said[PURR_NETWORK_PLACE_BYTES] = '\0';
    const size_t n = strlen(said);
    if (!n || n >= PURR_NETWORK_PLACE_BYTES) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = said[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    }
    memcpy(out, said, n + 1u);
    return true;
}

// A session says where its players meet again as a room's code and its key.
// A game's network has one text for both, which goes as the key, under a code
// that's no room's: whoever reads it is on the same network, and takes the
// key alone.
#define PLACE_CODE "222222"

void purr_network_match_after(purr_network_match *m, purr_session *session, const double now)
{
    if (!m->on) return;
    if (m->since > 0.0) m->since += purr_stood_still(m->now, now);
    m->now = now;
    const purr_network *network = &m->network;
    char code[PURR_ROOM_CODE_LENGTH + 1] = "";
    char key[PURR_ROOM_KEY_LENGTH + 1] = "";
    if (!purr_session_migrating(session, code, key)) {
        m->since = 0.0;
        const purr_session_status status = purr_session_status_of(session);
        if (!status.server && status.client.state == PURR_SESSION_OFFLINE) {
            m->on = false; // The match is over on this machine: its network has nothing more to say of it
            return;
        }
        if (network->failed && network->failed(network->self)) {
            m->on = false;
            purr_session_fail(session, PURR_DISCONNECT_FAILED);
            return;
        }
        if (status.server) {
            char place[PURR_NETWORK_PLACE_BYTES];
            const bool has = place_of(network, place);
            purr_session_set_room(session, has ? PLACE_CODE : "", place);
        }
        return;
    }
    if (!network->migrate || !network->migrated) {
        m->on = false; // Its host's network had a place to meet, and this build's has none
        purr_session_fail(session, PURR_DISCONNECT_SERVER_LEFT);
        return;
    }
    if (m->since == 0.0) {
        m->since = now > 0.0 ? now : 1e-9;
        network->migrate(network->self, key);
        return;
    }
    purr_transport made = {0};
    purr_address server = {0};
    const int moved = network->migrated(network->self, &made, &server);
    if ((moved == PURR_NETWORK_HOSTS || moved == PURR_NETWORK_JOINS) && carries(&made)) {
        m->since = 0.0;
        server.kind = PURR_ADDRESS_NETWORK;
        if (moved == PURR_NETWORK_HOSTS) purr_session_take_over(session, made, now);
        else purr_session_join(session, made, server, now);
        return;
    }
    if (made.close) made.close(made.self); // A transport with an answer that takes none
    if (moved == PURR_NETWORK_ENDED) {
        m->on = false;
        purr_session_fail(session, PURR_DISCONNECT_ENDED); // Its host ended it: the goodbye was lost
    } else if (moved != PURR_NETWORK_MOVING || now - m->since > 30.0) {
        m->on = false;
        purr_session_fail(session, PURR_DISCONNECT_TIMED_OUT);
    }
}

void purr_network_match_address(const purr_network_match *m, char out[PURR_NETWORK_ADDRESS_BYTES])
{
    char said[PURR_NETWORK_ADDRESS_BYTES + 1u] = {0};
    out[0] = '\0';
    if (!m->on || !m->network.address) return;
    m->network.address(m->network.self, said, PURR_NETWORK_ADDRESS_BYTES);
    said[PURR_NETWORK_ADDRESS_BYTES - 1u] = '\0';
    size_t n = 0;
    while (said[n] >= 0x20 && said[n] <= 0x7E) n++;
    memcpy(out, said, n);
    out[n] = '\0';
}
