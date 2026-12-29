// The scene of compiler/tests/e2e/identity_agent_run_test.c, which ticks the Purr this folder lowers to with the Navigation
// package, at 50 ticks a second: ground code makes and gives an object of its own, an L of two arms ten meters long, and
// those who walk it.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Agent = PurrNet.Cheetah.Game.Navigation.Agent;
using Place = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Agents", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Island());
        var prey = Spawn(new Prey(), new Place { localPosition = new Vector3(9, 0, 5) });
        Spawn(new Chaser { target = prey.GetComponent<Prey>().transform }, new Agent(), new Place { localPosition = new Vector3(1, 0, 1) });
        var shepherd = Spawn(new Shepherd { flock = new List<PurrNavMeshAgent>(), pasture = new Vector3(9, 0, 9), home = new Vector3(1, 0, 1) }).GetComponent<Shepherd>();
        Spawn(new Lent { to = shepherd }, new Agent { speed = 5 }, new Place { localPosition = new Vector3(2, 0, 1) });
        Spawn(new Lent { to = shepherd, at = 1 }, new Agent { speed = 2 }, new Place { localPosition = new Vector3(9, 0, 9) });
        Spawn(new Lent { to = shepherd, at = 2 }, new Agent(), new Place { localPosition = new Vector3(3, 0, 1) });
        Spawn(new Cart { stop = new Vector3(5, 0, 1) }, new Agent(), new Place { localPosition = new Vector3(1, 0, 1) });
    }
}
