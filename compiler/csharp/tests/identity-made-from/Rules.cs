// The scene of compiler/tests/e2e/identity_made_from_run_test.c: a Scout that looks at a Post, and one that looks at none.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Values made from another object, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var post = Spawn(new Post { hp = 7 }, new Transform { localPosition = new float3(1, 2, 3), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
        Spawn(new Scout { post = post.GetComponent<Post>() }, new Transform { localPosition = new float3(10, 0, 0), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
        Spawn(new Scout(), new Transform { localPosition = new float3(20, 0, 0), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
    }
}
