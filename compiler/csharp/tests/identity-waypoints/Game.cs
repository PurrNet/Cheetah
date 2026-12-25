// The corpus's TowerDefense path (Waypoints.cs, as `purr port` leaves it) and the walk of its Creep: the path is the
// Waypoints object's children, empty objects with no script, which the bake makes entities because the class asks
// what is under its object. objects.tprefab is what the bake writes of them (Unity's order, each its place), and
// compiler/tests/e2e/identity_waypoints_scene.purr the scene, which holds a Level that makes the path and a creep.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Waypoints", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject route, creep;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        Instantiate(route);
        Instantiate(creep);
    }
}
