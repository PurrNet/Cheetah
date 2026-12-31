// The scene of compiler/tests/e2e/identity_link_run_test.c, which ticks the Purr this folder lowers to with the Navigation
// package, at 50 ticks a second: two floors with a gap between them, a ladder over it, and two who cross, one by itself and one
// that leaps.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Agent = PurrNet.Cheetah.Game.Navigation.Agent;
using Link = PurrNet.Cheetah.Game.Navigation.Link;
using LinkInfo = PurrNet.Cheetah.Game.Navigation.LinkInfo;
using Place = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Links", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Yard());
        Spawn(new Ladder { open = true }, new Link { info = Rung() }, new Place { localPosition = new Vector3(10, 0, 0) });
        Spawn(new Planks(), new Place { localPosition = new Vector3(10, 0, 3) });
        Spawn(new Runner { post = new Vector3(18, 0, 0) }, new Agent(), new Place { localPosition = new Vector3(2, 0, 0) });
        Spawn(new Scout { post = new Vector3(18, 0, 0) }, new Place { localPosition = new Vector3(2, 0, 0) });
        Spawn(new Leaper { post = new Vector3(18, 0, 2) }, new Agent(), new Place { localPosition = new Vector3(2, 0, 2) });
    }

    // As the bake has a NavMesh Link of a scene
    static LinkInfo Rung() => new LinkInfo
    {
        start = new Vector3(-1.5f, 0, 0), end = new Vector3(1.5f, 0, 0), everyAgent = false, mask = 1, area = 0, reach = -1, rise = -1, single = true, sized = false, follows = false,
    };
}
