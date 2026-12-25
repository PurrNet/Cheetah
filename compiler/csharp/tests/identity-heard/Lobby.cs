using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Lobby : SimulatedIdentity
{
    public int number;
    public int players;
    public PlayerID last;
    public int heardAt = -1;
    public Seat seat;
    public bool full;
    public Vector3 place;

    // Changes its own fields, and a singleton: every Lobby hears a player join, in the entities' order
    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined joined, ref Score score)
    {
        players += 1;
        last = joined.player;
        heardAt = score.heard;
        score.heard += 1;
    }

    // Only the lobbies that are open, a filter written, and have a Roster, a test at the top that is one. It changes
    // another component of its entity and the entities it finds, names itself as a value, and leaves early.
    [On<Events.PlayerJoined>, Without<Closed>]
    void Seat(Events.PlayerJoined joined, ref Score score)
    {
        if (!TryGetComponent(out Roster roster)) return;
        if (roster.open == 0)
        {
            full = true;
            return;
        }
        foreach (var free in FindAll<Seat>())
        {
            if (free.taken) continue;
            free.taken = true;
            free.player = joined.player;
            free.entity.Send(new Seated { by = this });
            roster.open -= 1;
            seat = free;
            score.seated += 1;
            return;
        }
        full = true;
    }

    // Moves, reads where it is in the world, and calls a method of its own
    [On<Events.PlayerLeft>]
    void Leave(Events.PlayerLeft left)
    {
        transform.localPosition += Vector3.up * 2;
        place = transform.position;
        if (last == left.player) Clear();
    }

    void Clear()
    {
        players = 0;
        seat = null;
    }

    // Its own names are kept: the handler's loop and its rows take others
    [On<Events.PlayerLeft>]
    void Tally(Events.PlayerLeft left, ref Score score)
    {
        int everyLobby = 0;
        foreach (var each in FindAll<Lobby>())
            everyLobby += each.number;
        score.counted += everyLobby;
    }
}
