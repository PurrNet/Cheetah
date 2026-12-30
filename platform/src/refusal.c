// What purr/refusal.h says, and each front end's words for a Session call. A front end adds a row to `calls`.

#include "purr/refusal.h"

#include <stdio.h>
#include <string.h>

typedef struct call_names {
    const char *start, *open, *close, *join, *connect, *leave, *end, *kick, *kick_all, *ban, *unban;
    const char *finish; // What simulated code ends a match with
    const char *server; // What says whether this machine runs the match, NULL where a game has no name for it
    const char *hosting; // What says how its matches meet, and where it's changed
    const char *send_packet, *connected; // What sends a packet, and what tells of a match this machine is in
} call_names;

static const call_names calls[PURR_FRONTS] = {
    [PURR_FRONT_PURR] = {"Session.Start", "Session.Open", "Session.Close", "Session.Join", "Session.Connect", "Session.Leave",
                         "Session.End", "Session.Kick", "Session.KickAll", "Session.Ban", "Session.Unban", "Match.Finish()",
                         NULL, "--hosting", "Session.SendPacket", "Session.Connected"},
    [PURR_FRONT_UNITY] = {"Session.Start", "Session.Open", "Session.Close", "Session.Join", "Session.Connect", "Session.Leave",
                          "Session.End", "Session.Kick", "Session.KickAll", "Session.Ban", "Session.Unban", "Match.Finish()", NULL,
                          "Hosting Mode on the PurrRunner", "Session.SendPacket", "Session.Connected"},
    [PURR_FRONT_GODOT] = {"Session.start", "Session.open", "Session.close", "Session.join", "Session.connect_to", "Session.leave",
                          "Session.end", "Session.kick", "Session.kick_all", "Session.ban", "Session.unban", "Match.finish()", NULL,
                          "Project Settings > Cheetah > Hosting Mode", "Session.send_packet", "Session.connected"},
    [PURR_FRONT_GODOT_CSHARP] = {"Session.Start", "Session.Open", "Session.Close", "Session.Join", "Session.Connect",
                                 "Session.Leave", "Session.End", "Session.Kick", "Session.KickAll", "Session.Ban", "Session.Unban",
                                 "Match.Finish()", NULL, "Project Settings > Cheetah > Hosting Mode", "Session.SendPacket",
                                 "Session.Connected"},
    [PURR_FRONT_WEB] = {"Session.start", "Session.open", "Session.close", "Session.join", "Session.join", "Session.leave",
                        "Session.end", "Session.kick", "Session.kickAll", "Session.ban", "Session.unban", "Match.finish()",
                        "status.server", "Simulation.load's `hosting`", "Session.sendPacket", "Session.onConnected"},
    [PURR_FRONT_UNREAL] = {"Start", "Open", "Close", "Join", "ConnectTo", "Leave", "EndMatch", "KickPlayer", "KickAll",
                           "BanPlayer", "UnbanPlayer", "Match::Finish()", "IsServer",
                           "Project Settings > Plugins > PurrNet Cheetah > Hosting Mode", "SendPacket", "OnConnected"},
};

static const char *call_named(const call_names *n, const purr_session_request_kind kind)
{
    switch (kind) {
    case PURR_REQUEST_START: return n->start;
    case PURR_REQUEST_JOIN: return n->join;
    case PURR_REQUEST_CONNECT: return n->connect;
    case PURR_REQUEST_LEAVE: return n->leave;
    case PURR_REQUEST_OPEN: return n->open;
    case PURR_REQUEST_CLOSE: return n->close;
    case PURR_REQUEST_KICK: return n->kick;
    case PURR_REQUEST_KICK_ALL: return n->kick_all;
    case PURR_REQUEST_END: return n->end;
    case PURR_REQUEST_BAN: return n->ban;
    case PURR_REQUEST_UNBAN: return n->unban;
    default: return "The request";
    }
}

void purr_refusal_text(char out[PURR_REFUSAL_BYTES], const purr_front front, const purr_refusal why,
                       const purr_session_request *request, const char *room)
{
    const call_names *n = &calls[(uint32_t)front < PURR_FRONTS ? front : PURR_FRONT_PURR];
    const char *call = call_named(n, request->kind);
    const unsigned player = (unsigned)request->player.id, port = (unsigned)request->port;
#define SAY(...) snprintf(out, PURR_REFUSAL_BYTES, __VA_ARGS__)
    switch (why) {
    case PURR_REFUSED_NOT:
        out[0] = '\0';
        break;
    case PURR_REFUSED_NO_MATCH:
        SAY("%s: this machine is in no match, so this does nothing. Only the machine that runs a match can call it, while "
            "the match goes on.", call);
        break;
    case PURR_REFUSED_GUEST:
        if (n->server) SAY("%s: another machine runs this match, so this does nothing. Check %s first: only the machine others "
                           "joined can.", call, n->server);
        else SAY("%s: another machine runs this match, so this does nothing. Only the machine others joined can.", call);
        break;
    case PURR_REFUSED_CONSENSUS:
        if (request->kind == PURR_REQUEST_END)
            SAY("%s: no machine runs a Consensus room's match, so this does nothing. Simulated code can end it for everyone with "
                "%s, and %s leaves it on this machine only.", call, n->finish, n->leave);
        else SAY("%s: no machine runs a Consensus room's match, so this does nothing. Simulated code can end it with %s, and "
                 "nobody can be sent out of it.", call, n->finish);
        break;
    case PURR_REFUSED_OWN:
        SAY("%s: player %u is this machine's own, who runs the match, so this does nothing. Call %s to end it for everyone.",
            call, player, n->end);
        break;
    case PURR_REFUSED_NOBODY:
        SAY("%s: the player is nobody. Give one of the match's players, such as an object's owner.", call);
        break;
    case PURR_REFUSED_ABSENT:
        SAY("%s: player %u isn't in the match, so this does nothing. They may have left already.", call, player);
        break;
    case PURR_REFUSED_UNKNOWN:
        SAY("%s: no player %u has played in this match, so this does nothing.", call, player);
        break;
    case PURR_REFUSED_NOT_BANNED:
        SAY("%s: player %u isn't banned from this match, so this does nothing.", call, player);
        break;
    case PURR_REFUSED_SHARDS:
        SAY("%s: a match split into shards can't send players out of it, so this does nothing.", call);
        break;
    case PURR_REFUSED_IN_MATCH:
        SAY("%s: this machine is in a match already%s%s, so nothing opens. Call %s first to open one of its own.", call,
            room[0] ? ", in the room " : "", room, n->leave);
        break;
    case PURR_REFUSED_ROOMS:
        SAY("%s: the game's network opens a room as the first player joins it, so nothing opens. Call %s with the room's name.",
            call, n->join);
        break;
    case PURR_REFUSED_PORT:
        SAY("%s: %u is no port. Give one from 1 to 65535.", call, port);
        break;
    case PURR_REFUSED_PORT_TAKEN:
        SAY("%s: this machine can't take players on port %u, so the match stays closed. Another program may have the port: "
            "close it, or give another port.", call, port);
        break;
    case PURR_REFUSED_NETWORK:
        SAY("%s: the game's own network couldn't open the match, so it stays closed. The error before this one says why. If there's "
            "none, check that the network is set up and running.", call);
        break;
    case PURR_REFUSED_CODE:
        if (request->kind == PURR_REQUEST_CONNECT)
            SAY("%s: the address is empty. Give the machine's, as in \"192.168.1.20\".", call);
        else SAY("%s: the room's code is empty. Give the code its host sees.", call);
        break;
    case PURR_REFUSED_SCENE:
        SAY("%s: no scene of the game is named \"%s\". Check its name, and that the game was built with it.", call, request->text);
        break;
    case PURR_REFUSED_KIND:
        SAY("%s isn't one this host takes.", call);
        break;
    case PURR_REFUSED_SINGLE:
        SAY("%s: this game is set to Single Player, so no other machine is in its matches and this does nothing. To play with "
            "others, change %s to Consensus or Player Hosted. For one player, call %s.", call, n->hosting, n->start);
        break;
    case PURR_REFUSED_SERVED:
        SAY("%s: this game's matches run on a dedicated server, so this machine opens none. Join the server's with %s, or change "
            "%s to Consensus or Player Hosted.", call, n->connect, n->hosting);
        break;
    case PURR_REFUSED_ROOM_CODE:
        SAY("%s: \"%.32s\" can't be a room's code. A code has 6 characters: letters and digits, without I, O, 0 or 1.", call,
            request->text);
        break;
    case PURR_REFUSED_OTHER_ROOM:
        if (room[0]) SAY("%s: this machine's match has the room %s already, so %s isn't opened. Call %s first to open another.", call,
                         room, request->text, n->end);
        else SAY("%s: this machine's match opens a room with a random code already, so %s isn't opened. Call %s first, then open it.",
                 call, request->text, n->end);
        break;
    case PURR_REFUSED_NETWORK_ROOMS:
        SAY("%s: the game's own network names its matches, so it takes no room code. Set the name where that network is set up, "
            "and open without a code.", call);
        break;
    case PURR_REFUSED_NETWORK_CODE:
        SAY("%s: \"%.32s\" can't be this match's code. Use up to 63 characters: the letters A to Z, digits, spaces and "
            "symbols.", call, request->text);
        break;
    case PURR_REFUSED_FULL:
        SAY("%s: the match this machine runs has no player's place left, so this machine's player can't join it. Try again "
            "once somebody leaves.", call);
        break;
    case PURR_REFUSED_PORT_ONLY:
        SAY("%s: this machine can't take players on port %u, so they can only join by the room's code. Another program may have the "
            "port: close it, or give another port.", call, port);
        break;
    }
#undef SAY
}

void purr_packet_refusal(char out[PURR_REFUSAL_BYTES], const purr_front front, const purr_packet_result result, const char *name,
                         const uint32_t size, const purr_session_state state, const bool watches)
{
    const call_names *n = &calls[(uint32_t)front < PURR_FRONTS ? front : PURR_FRONT_PURR];
#define SAY(...) snprintf(out, PURR_REFUSAL_BYTES, __VA_ARGS__)
    switch (result) {
    case PURR_PACKET_SENT:
        out[0] = '\0';
        break;
    case PURR_PACKET_NO_MATCH:
        if (watches) SAY("%s: this machine runs the match with no player in it, and only players send packets, so %.128s wasn't sent. Send "
                         "it from a machine that joined, or start the match with a player here.", n->send_packet, name);
        else if (state == PURR_SESSION_CONNECTING)
            SAY("%s: this machine isn't in the match yet, so %.128s wasn't sent. Send it after %s.", n->send_packet, name, n->connected);
        else SAY("%s: this machine is in no match, so %.128s wasn't sent. Send it after %s.", n->send_packet, name, n->connected);
        break;
    case PURR_PACKET_TOO_BIG:
        SAY("%s: %.128s takes %u bytes and a packet holds %u, so it wasn't sent. Make its lists or text shorter, or send it in parts.",
            n->send_packet, name, (unsigned)size, (unsigned)PURR_PACKET_BYTES);
        break;
    case PURR_PACKET_TOO_OFTEN:
        SAY("%s: a machine sends 60 packets of one type a second, so this %.128s wasn't sent. Put several in one, or send it less "
            "often.", n->send_packet, name);
        break;
    case PURR_PACKET_TOO_MANY:
        SAY("%s: a machine sends 240 packets of all types a second, so this %.128s wasn't sent. Send some of them less often.",
            n->send_packet, name);
        break;
    case PURR_PACKET_NO_RELAY:
        SAY("%s: this room's relay is from before packets, so %.128s wasn't sent. Update the relay, or join a room on one that is up "
            "to date.", n->send_packet, name);
        break;
    }
#undef SAY
}

const char *purr_command_refusal(const purr_command_result result, const bool connecting)
{
    switch (result) {
    case PURR_COMMAND_SENT: return "";
    case PURR_COMMAND_OFFLINE:
        return connecting ? "this machine isn't in the match yet. Send commands once it has joined."
                          : "this machine is in no match. Send commands once it has started or joined one.";
    case PURR_COMMAND_FULL: return "too many commands are waiting to be sent. Send less often, or use input for what's held down.";
    case PURR_COMMAND_UNKNOWN: return "the game running has no such command. Build it again.";
    case PURR_COMMAND_SHAPE: return "its values aren't laid out as the game running has them. Build it again.";
    case PURR_COMMAND_UNPLAYED: return "this machine runs the match with no player in it, and only players send commands. Send it from a "
                                       "machine that joined, or start the match with a player here.";
    case PURR_COMMAND_TEXT: return "its text or lists are too long for one command. Send less at once, or in several commands.";
    }
    return "";
}
