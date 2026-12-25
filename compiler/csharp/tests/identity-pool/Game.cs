// Unity's objects in the simulation's collections, run (compiler/tests/e2e/identity_pool_test.c): the corpus's
// ObjectPool, which keeps a Queue<GameObject> for each kind in a Dictionary<string, Queue<GameObject>> and a
// Dictionary<GameObject, string> from each object to its kind, and a User that takes orbs from it and gives them back.
// objects.tprefab is what Unity's bake writes of the prefabs, and compiler/tests/e2e/identity_pool_scene.purr the
// scene, which holds the pool and the User.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Pool", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
