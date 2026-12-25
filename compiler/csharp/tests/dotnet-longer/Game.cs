using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Everyday C# that stands for longer C#", tickRate = 30, maxPlayers = 2)]

// Everyday C# that stands for longer C# (a method named where LINQ or a list takes a function, `goto case`, a local
// function that uses its class), each held to what C# gives tick by tick (compiler/tests/e2e/dotnet_longer_test.c).

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Named());
        Spawn(new Phases());
        Spawn(new Within());
        Spawn(new Waited());
    }
}

public enum Phase { Idle, Chase, Cast, Dead }

[Serializable]
public class Loot
{
    public int weight;
    public string id;
    public int price;

    // A local function in a data class's method, of its own fields
    public int Worth(int times)
    {
        int One(int extra) => weight * price + extra;
        return One(times) + One(1);
    }
    public bool Heavy() => weight > 4;
}

public static class Rules
{
    public static bool IsHeavy(Loot loot) => loot.weight > 4;
    public static int Weight(Loot loot) => loot.weight;
    public static bool IsOdd(int n) => n % 2 != 0;
    public static int Half(int n) => n / 2;
    public static int Bigger(int a, int b) => a > b ? a : b;
}
