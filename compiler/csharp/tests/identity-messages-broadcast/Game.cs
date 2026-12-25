// BroadcastMessage and SendMessageUpwards by a name, run (compiler/tests/e2e/identity_messages_broadcast_run_test.c):
// each class of the game with a method of that name hears it on each object the search goes through (what is under
// the object, or above it), the classes in the order of their files and each class's objects in Unity's order of
// them. objects.tprefab is the tree the bake writes, and compiler/tests/e2e/identity_messages_broadcast_run_scene.purr
// the scene, which holds a Level that makes it.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Broadcast", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject tree;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Instantiate(tree);
}
