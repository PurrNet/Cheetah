// A pool and a line the Inspector decides in one class:
// what `Instantiate` made and turned off is the entity's, a spawn alone, kept or not
// (the turn is the entity's: Identity.Active.Pool, MadeTurned, which the effects' study asks too), and what it made and
// only destroyed after a time is the Inspector's to decide, written both ways. compiler/tests/e2e/identity_either_pool_test.c
// ticks the Purr this lowers to, with objects.tprefab beside it for what Unity's bake writes of the prefabs.

using PurrNet.Cheetah;

[assembly: Settings(title = "Either pool", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
