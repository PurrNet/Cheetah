// The game packages/test/unity_made_csharp_test.c runs with the Box2D package and what it adds to a Unity
// project: 50 ticks a second.

using PurrNet.Cheetah;

[assembly: Settings(title = "Unity's Rigidbody2D of an object just spawned, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }
