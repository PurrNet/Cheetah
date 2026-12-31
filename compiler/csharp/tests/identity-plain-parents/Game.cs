// What a Unity project's code asks that the plain GameObjects above an object answer, those with no script: its place under
// its parent, what is above it, and its place among those beside it. The facts of each class say so, and the bake makes
// such a GameObject an entity where one is asked (compiler/cli/unity_plain.inc, compiler/cli/tests/unity_plain_test.c).
// Lowered as an assembly of a Unity project is (project.txt), which is what has scenes.

using PurrNet.Cheetah;

[assembly: Settings(title = "Plain", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }
