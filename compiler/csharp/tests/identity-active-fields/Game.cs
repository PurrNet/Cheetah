// Objects turned off and on through plain GameObject fields, as a developer writes them in Unity: one field, `?.`, an
// array and a list of them, in a `foreach`, by a number and in a list's ForEach, through a helper that's handed one, and
// from a command. Which object is in a field is the Inspector's to say, so none needs a simulated class of its own.
// compiler/tests/e2e/identity_active_fields_test.c ticks the Purr this lowers to.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Active fields", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var up = Spawn(new Blade()).GetComponent<Blade>().gameObject;
        var down = Spawn(new Blade()).GetComponent<Blade>().gameObject;
        var first = Spawn(new Blade()).GetComponent<Blade>().gameObject;
        var second = Spawn(new Blade()).GetComponent<Blade>().gameObject;
        var third = Spawn(new Blade()).GetComponent<Blade>().gameObject;
        var handed = Spawn(new Blade()).GetComponent<Blade>().gameObject;
        Spawn(new Stick { up = up, down = down, pair = new List<GameObject> { first, second }, spares = new List<GameObject> { third }, handed = handed });
    }
}

public static class Turns
{
    public static void Show(GameObject shown, bool on) => shown.SetActive(on); // expect: PCS0938
}
