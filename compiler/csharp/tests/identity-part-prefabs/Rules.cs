// The game packages/test/unity_part_prefabs_test.c runs: 50 ticks a second.

using PurrNet.Cheetah;

[assembly: Settings(title = "A prefab held by a component of its root's, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }
