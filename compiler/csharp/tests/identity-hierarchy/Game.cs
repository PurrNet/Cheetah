// What is above an entity, as Unity's Transform says it: `transform.parent` read, tested and set, `SetParent`,
// `transform.root`, `IsChildOf`, for the code's own entity and through a reference, each form once. The simulation
// keeps each entity's parent: the World answers it, and the entity is given one when the tick ends.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Hierarchy", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mark = Spawn(new Mark());
        Spawn(new Climber { target = mark.GetComponent<Mark>() });
    }
}
