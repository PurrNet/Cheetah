// Unity's objects kept in the simulation's collections, run (compiler/tests/e2e/identity_kept_test.c): a static
// Dictionary<string, List<Transform>>, a List<List<GameObject>>, a Dictionary<Transform, int> with its keys and its
// entries looped over, a HashSet<Transform>, a property that hands on a Transform[] field, a method called for a child
// found with GetChild, and a prefab made under the object. objects.tprefab is what Unity's bake writes of the
// prefabs, and compiler/tests/e2e/identity_kept_scene.purr the scene, which holds the Keeper.

using PurrNet.Cheetah;

[assembly: Settings(title = "Kept", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
