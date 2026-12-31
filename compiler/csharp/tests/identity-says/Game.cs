using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What structs say of themselves", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// Written before any text asks for it, with nothing else in it
public struct Closed : ISingleton
{
    public override string ToString() => "closed";
}

// ...and between two others
public struct Bank : ISingleton
{
    public Price kept;
    public bool Rich() => kept.coins > 100;
    public override string ToString()
    {
        if (Rich())
            return "a full bank";
        return $"{kept} in the bank";
    }
}

public struct Tally : ISingleton
{
    public int sales;
    public int Double() => sales * 2;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned, ref Bank bank)
    {
        bank.kept.coins = 9;
        Spawn(new Shop());
    }

    [Simulate]
    static void Report(ref Tally tally, Bank bank, Closed closed)
    {
        tally.sales += 1;
        Safe.most = tally.sales;
        if (tally.sales == 3)
            UnityEngine.Debug.Log($"{bank}, {closed}, {tally.Double()} sold");
    }
}
