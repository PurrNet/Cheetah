// Rounds kept under a holder saved off, taken out from under it and put back, in a game with no SetActive anywhere: in
// Unity one is on as it comes out and off as it goes back in, with every message of a turn, so it is here. Lowered as an
// assembly of a Unity project is (project.txt), which is where an object can be saved off; bake.purr is what the build
// declares, objects.tprefab what it writes of the prefabs, and compiler/tests/e2e/identity_active_moved_scene.purr the
// scene, which holds the Level that makes the Rig. Run in compiler/tests/e2e/identity_active_moved_test.c.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Moved", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject rig;

    [On<Events.EarlySpawned>] void OnEarlySpawned() => Instantiate(rig);
}
