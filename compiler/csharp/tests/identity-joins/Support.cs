// Where step 3a's forms meet what dev's places and reads brought with them: a read kept in a local for a run of
// statements (Lowerer.Identity.Shared.cs) is made again after a property's `set` and after `??=`, and is never made
// in front of the `?.` that guards it; a Transform's angles are read, the entity's own and another's, in its own
// space and the world's; and a Transform kept through `?.` and `??` is the entity it is of.
//
// The scene: two marks, a picker that names nothing, a picker that names both marks and the first picker, a compass,
// and a compass that sees the first.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Joins", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var low = Spawn(new Mark { worth = 10, rank = 1 });
        var high = Spawn(new Mark { worth = 20, rank = 2 });
        var idle = Spawn(new Picker());
        Spawn(new Picker { low = low.GetComponent<Mark>(), high = high.GetComponent<Mark>(), next = idle.GetComponent<Picker>() });
        var north = Spawn(new Compass());
        Spawn(new Compass { seen = north.GetComponent<Compass>() });
    }
}
