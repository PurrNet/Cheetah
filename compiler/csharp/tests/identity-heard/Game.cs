// Identities that hear the match's own events: a player joining or leaving is sent to the match, not to an object,
// and every object that has the class hears it, in the entities' order. Each form once: a method that changes its own
// fields, one that only reads them, one that names nothing of its own, filters (written, and a test at the top),
// another component of its entity, a singleton, the entities it finds, its transform, a method of its own, one
// its class overrides, and this machine's ([Local]).
//
// compiler/tests/e2e/identity_heard_run_test.c runs the Purr this lowers to, and holds what each class is left with.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Heard", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { }
public struct Closed : IComponent { }
public struct Seated : IEvent { public Lobby by; }
public struct Freed : IEvent { public PlayerID player; }

public struct Score : ISingleton
{
    public int heard;   // How many times a Lobby heard a join: the order each heard it in
    public int order;   // The lobbies' numbers in the order a loop over them goes, a digit each
    public int seated;
    public int taken;
    public int counted;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Lobby { number = 1 }, new Roster { open = 1 }).GetComponent<Lobby>();
        first.transform.localPosition = new Vector3(10, 0, 0);
        Spawn(new Lobby { number = 2 }, new Roster { open = 3 });
        Spawn(new Lobby { number = 3 }, new Roster { open = 3 }, new Closed());
        // No Roster, and under the first: where it is in the world is the first's place and its own
        var hung = Spawn(new Lobby { number = 4 }, new Hung { under = first }).GetComponent<Lobby>();
        hung.transform.localPosition = new Vector3(1, 0, 0);
        Spawn(new Seat());
        Spawn(new Seat());
        Spawn(new Seat());
        Spawn(new Board());
        Spawn(new Board { players = 5 });
        Spawn(new Greeter());
        Spawn(new LoudGreeter());
    }

    // The same loop written by hand: the order its rows come in is the order the lobbies hear a join in
    [On<Events.PlayerJoined>]
    static void Order(Events.PlayerJoined joined, ref Score score)
    {
        score.order = 0;
        foreach (var lobby in FindAll<Lobby>())
            score.order = score.order * 10 + lobby.number;
    }
}
