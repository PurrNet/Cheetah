// The game packages/test/unity_made_uses_test.c runs: 50 ticks a second.

using PurrNet.Cheetah;

[assembly: Settings(title = "An object the code has just spawned, read and called, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }
