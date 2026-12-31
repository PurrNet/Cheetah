// The game packages/test/unity_top_spin_test.c runs with Box3D and Box2D and what they add to a Unity project: 50 ticks a second.

using PurrNet.Cheetah;

[assembly: Settings(title = "How fast Unity's bodies spin at most, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }
