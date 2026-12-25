// Unity's searches of what is under an object and above it, run (compiler/tests/e2e/identity_under_run_test.c):
// GetComponentInChildren, GetComponentsInChildren and GetComponentsInParent, with and without `includeInactive`, as
// objects are turned off, every child of one is destroyed in a loop, a parent is destroyed with what is under it, and
// a prefab is made under an object. objects.tprefab is what the bake writes of the tree (Unity's order, B and A1 with
// no script), and compiler/tests/e2e/identity_under_run_scene.purr the scene, which holds a Level that makes it.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Under", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject tree;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Instantiate(tree);
}
