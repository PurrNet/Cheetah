// A method of a new object's called on the lines right after its Instantiate:
// a Launcher shoots a Shot and calls its `Seek`, under a test of whether
// it has one, and trains a Unit and calls its `MoveTo` and `Place`. Each only sets the object's own fields, or its
// place, from what it is handed and constants, so each call is those sets, made with the object; under a test of the
// Launcher's own, the object is made on each side of it.
// compiler/tests/e2e/identity_made_calls_test.c runs it, with objects.tprefab for what Unity's bake writes of the
// prefabs and identity_made_calls_scene.purr for the scene that holds the Tower.

using PurrNet.Cheetah;

[assembly: Settings(title = "Calls on what is made", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }
