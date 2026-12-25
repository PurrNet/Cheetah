// The scene and what is spawned: a spare Mark (worth 9, rank 5), a prey (worth 4, rank 2) that leaves the match at
// the end of its third tick, a Tag, a looker that names the prey, the spare and the Tag, and a loner that names
// nothing.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Tested", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var spare = Spawn(new Mark { worth = 9, rank = 5 });
        var prey = Spawn(new Mark { mortal = true });
        var tag = Spawn(new Tag());
        Spawn(new Looker { target = prey.GetComponent<Mark>(), spare = spare.GetComponent<Mark>(), tag = tag.GetComponent<Tag>() });
        Spawn(new Looker());
    }
}
