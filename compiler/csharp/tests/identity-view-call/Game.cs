// The game this folder's classes run in: two knights, rivals, struck every fourth tick by a static system that also
// calls a [ViewCall] method on the component it is handed, and a static one of a plain static class.
using UnityEngine;
using PurrNet.Cheetah;
using Time = PurrNet.Cheetah.Builtins.Time;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Damage : IEvent { public int amount; }

public static partial class Banner
{
    public static int shown;

    [ViewCall] public static void Flash(int hp, Color color)
    {
        shown = hp;
        PlayerPrefs.SetInt("hp", hp);
        PlayerPrefs.SetFloat("red", color.r);
    }

    // An extension method: `blows.Badge(7)` sends `blows` as its first value, and 7 as its second
    [ViewCall] public static void Badge(this int blows, int stars) => PlayerPrefs.SetInt("badge", blows * 10 + stars);

    [ViewCall, Verified] static void Tolled(long tick) => PlayerPrefs.SetString("tolled", tick.ToString());

    [Simulate]
    static void Toll(in Time time)
    {
        if (time.tick % 16 == 0) Tolled(time.tick);
    }
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Knight()).GetComponent<Knight>();
        Spawn(new Paladin { hp = 9, rival = first });
    }

    [Simulate]
    static void Strike(Knight knight, Entity entity, in Time time)
    {
        if (time.tick % 4 != 0) return;
        entity.Send(new Damage { amount = 3 });
        knight.Cheer(0.5f, default);
        int blows = 3;
        blows.Badge(7);
    }
}
