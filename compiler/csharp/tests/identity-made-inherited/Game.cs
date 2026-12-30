// What a new object's class has from the one above it, on the lines right after its Instantiate or Spawn: a field set,
// a method that sets one, a method that changes one, and one its class overrides. A Cave makes one each tick, asks one
// more thing of it each time, and reads back what it then is.
// compiler/tests/e2e/identity_made_inherited_test.c runs it, with objects.tprefab for what Unity's bake writes of the
// prefabs and identity_made_inherited_scene.purr for the scene that holds the Cave.

using PurrNet.Cheetah;

[assembly: Settings(title = "What is made has what its class inherits", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }
