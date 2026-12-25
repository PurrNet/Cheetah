// Unity's objects found by their names, run (compiler/tests/e2e/identity_names_test.c): `transform.Find` of a child
// and of a path, `GameObject.Find` of a name, of a path and of a path from the scene's top, an object turned off that
// one finds and the other doesn't, an entity's place among its siblings and a move to the last place, and a change
// through each child `GetChild` gives in a counted loop. objects.tprefab is what Unity's bake writes of the objects (a
// scene's, under an entity with no Transform), and compiler/tests/e2e/identity_names_scene.purr the scene, which holds
// a Level that makes them.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Names", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject objects;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        Instantiate(objects);
    }
}
