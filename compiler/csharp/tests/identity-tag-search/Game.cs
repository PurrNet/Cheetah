// The scene the search's fixture runs in: two turrets at the origin, one aiming at "Enemy" (the field's default) and one
// at "Boss" (given where it is made), and creeps walking toward them. This game is run:
// compiler/tests/e2e/identity_tag_search_run_test.c compares what each turret holds with the C#, worked out by hand.

using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Transform = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Tag search", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Turret());
        Spawn(new Turret { enemyTag = "Boss" });
        Spawn(new Creep(), new Transform { localPosition = new float3(9, 0, 0) });
        Spawn(new Creep(), new Transform { localPosition = new float3(12, 0, 0) });
        Spawn(new Creep { kind = "Boss" }, new Transform { localPosition = new float3(10, 0, 0) });
    }
}
