// A clip's turns in a game whose code turns no object: lowered as an assembly of a Unity project is (project.txt), with what
// the build declares in bake.purr and what it writes of the prefabs in objects.tprefab.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Clips", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject fighter;

    [On<Events.EarlySpawned>] void OnEarlySpawned() => Instantiate(fighter);
}
