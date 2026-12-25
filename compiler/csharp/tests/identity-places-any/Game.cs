// What a read of another entity's place keeps of the Transforms GameObjects offer: the Transforms of the entities
// that can have the reference's class, and no other. The reference says its class (`public Mark target;` is an
// `Entity<Mark>`), so purrc knows the read reaches a Mark: 1 of the game's 3 Transforms is kept, where a plain
// entity, which could name any, kept all 3. purrc_transform_kept_places pins it.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Any place", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Still());
        var mark = Spawn(new Mark());
        Spawn(new Watcher { target = mark.GetComponent<Mark>() });
    }
}
