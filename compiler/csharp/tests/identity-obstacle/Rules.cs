// The scene of compiler/tests/e2e/identity_obstacle_run_test.c, which ticks the Purr this folder lowers to with the Navigation
// package, at 50 ticks a second: two rooms with a doorway between them, a door in it, a crate behind it, and a guard who goes
// through.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Agent = PurrNet.Cheetah.Game.Navigation.Agent;
using Obstacle = PurrNet.Cheetah.Game.Navigation.Obstacle;
using Place = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Doors", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Yard());
        Spawn(new Door(), new Obstacle { size = new Vector3(0.5f, 2, 4), carves = true }, new Place { localPosition = new Vector3(10, 0, 0) });
        Spawn(new Crate { size = new Vector3(2, 2, 2) }, new Place { localPosition = new Vector3(15, 0, 0) });
        Spawn(new Guard { post = new Vector3(19, 0, 0) }, new Agent(), new Place { localPosition = new Vector3(2, 0, 0) });
    }
}
