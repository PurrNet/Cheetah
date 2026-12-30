// The scene of compiler/tests/e2e/identity_tilemap_run_test.c, which ticks the Purr this folder lowers to with the Tiles package,
// at 50 ticks a second. What the bake would write of its tiles is in objects.tprefab, and the map in the test's own scene file.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Place = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Digging", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Digger(), new Place { localPosition = new Vector3(2.5f, 2.5f, 0) });
}
