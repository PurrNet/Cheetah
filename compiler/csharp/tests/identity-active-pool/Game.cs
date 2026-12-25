// A pool that fills itself: the Gun makes three Shots
// from a prefab in its Start, turns each off on the line after, sets its speed under a test of whether it has a
// Shot, and keeps it, then a spare kept before it is turned off; in its fifth tick it turns the first that is off on.
// compiler/tests/e2e/identity_active_pool_test.c ticks the Purr this lowers to, with objects.tprefab beside it for what
// Unity's bake writes of the prefabs.

using PurrNet.Cheetah;

[assembly: Settings(title = "Active pool", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }
