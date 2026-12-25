// What a method's reach of its own entity's place in the world keeps of the Transforms GameObjects offer: its own
// entity's and no other, whether the read is in the method that runs each tick or in one that method calls. What is
// above an entity, asked (`transform.parent`, `transform.root`, `IsChildOf`), keeps none.
// purrc_transform_kept_places asks purrc, with a GameObject for each class.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Own places", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Still());
        Spawn(new Facing());
        var walker = Spawn(new Walker());
        Spawn(new Rooted { other = walker.GetComponent<Walker>() });
    }
}
