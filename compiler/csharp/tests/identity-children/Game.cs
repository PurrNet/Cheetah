// What is under an entity, as Unity's Transform says it: `transform.childCount`, `transform.GetChild(i)`, a `foreach`
// over a `transform`, `DetachChildren()`, for the code's own entity, through a reference, through a Transform the code
// keeps and through what a call gives, each form once. The World gives an entity's children in the order they were
// given their parent, as Unity keeps a Transform's.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Children", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var rack = Spawn(new Rack()).GetComponent<Rack>();
        Spawn(new Slot()).GetComponent<Slot>().transform.SetParent(rack.transform);
    }
}
