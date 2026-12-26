// Plain GameObject and Transform references in simulated code, as a developer writes them in Unity: one set to another,
// one of two, one in a local, in a struct's field, found in a loop, asked whether it is on, and spawned then placed. None
// is named by its class. compiler/tests/e2e/identity_object_uses_test.c ticks the Purr this lowers to.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Object uses", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

[Serializable]
public struct Row
{
    public GameObject shown;
    public Transform at;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Lamp()).GetComponent<Lamp>();
        first.transform.position = new Vector3(5, 0, 0);
        var second = Spawn(new Lamp()).GetComponent<Lamp>();
        second.transform.position = new Vector3(2, 0, 0);
        var third = Spawn(new Lamp()).GetComponent<Lamp>();
        third.transform.position = new Vector3(9, 0, 0);
        var fourth = Spawn(new Lamp()).GetComponent<Lamp>();
        fourth.transform.position = new Vector3(7, 0, 0);
        Spawn(new Keeper { first = first.gameObject, second = second.gameObject, marked = third.transform, row = new Row { shown = fourth.gameObject, at = fourth.transform },
            all = new List<GameObject> { first.gameObject, second.gameObject, third.gameObject } });
    }
}
