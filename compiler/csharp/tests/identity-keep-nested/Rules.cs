// Objects that their own code keeps across scene loads and that are children where they are made: each comes out from
// under its parent first, `transform.SetParent(null)`, as Unity keeps only an object at the top of its scene. In a
// method the simulation runs (Steward.cs, Moth.cs), and in Unity's own messages, with a static (Warden.cs, Usher.cs) and with
// none (Bell.cs, Lamp.cs). ../identity-errors/Stays.cs has the lines the match can't follow.
//
// compiler/tests/e2e/identity_keep_nested_run_test.c runs the Purr this lowers to on objects.tprefab, and holds what is
// left when the scene goes.

using PurrNet.Cheetah;

[assembly: Settings(title = "Kept", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Next : IScene { }
