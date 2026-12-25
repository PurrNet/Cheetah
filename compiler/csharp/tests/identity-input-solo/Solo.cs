// Unity's `Input` in a game of one player: nothing is said of an
// object nobody owns, since the host's devices are the one player's. And the three ways a method comes by its
// devices beside being handed them for its object: a lambda in a method's own lines reads the method's, a static
// method that declares a `Devices` parameter reads `Input` through that one by its name, and a static method that
// declares none is handed them.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Solo", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public struct Paused : ISingleton
{
    public bool on;
    public int skips;
    public int starts;
}

public class Solo : SimulatedIdentity
{
    public int jumps;
    public List<int> scores = new List<int>();

    // system Solo_Update(mut Solo solo, Devices devices): no owner asked for, and no hint in a game of one
    [Simulate] public void OnTick()
    {
        if (Input.GetKeyDown(KeyCode.Space)) jumps++;
        // A lambda reads the devices its method is handed
        scores.Sort((a, b) => Input.GetKey(KeyCode.R) ? b.CompareTo(a) : a.CompareTo(b));
    }
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Solo());
    }

    // The static spelling's own parameter is the one `Input` reads through
    [Simulate]
    static void Toggle(ref Paused paused, Devices pad)
    {
        if (Input.GetKeyDown(KeyCode.Escape)) paused.on = !paused.on;
        if (pad.gamepad.start.down) paused.starts++;
    }

    // ...and a static method that declares none is handed them
    [Simulate]
    static void Skip(ref Paused paused)
    {
        if (Input.GetKeyDown(KeyCode.Tab)) paused.skips++;
    }
}
