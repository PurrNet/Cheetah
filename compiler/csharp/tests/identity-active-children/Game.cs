// Objects that are off and what is under them, run (compiler/tests/e2e/identity_active_children_test.c): a turn goes
// down to what is under the object and stops at an object off by itself, a turn on under an object that is off
// leaves it off, an object given a parent that is off is off, the children of an object saved off wake as it is
// turned on, the children of an object made off wait for their Start, and a turn and a change of parent or a destroy
// in one tick are worked out in the order the code ran them. objects.tprefab is what the bake writes of the tree, and
// compiler/tests/e2e/identity_active_children_scene.purr the scene, which holds a Level that makes it.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Children", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject tree;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Instantiate(tree);
}
