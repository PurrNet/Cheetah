using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Main : IScene { }

public struct RaceResult
{
    public PlayerID Winner;
    public Dictionary<PlayerID, int> Laps;
}

public partial class Race : SimulatedIdentity
{
    [MatchResult] public static RaceResult Result { get; set; }
    public int Lap;

    [Simulate]
    void Run()
    {
        Lap++;
        if (OwnerId == default) return;
        var laps = Result.Laps;
        laps[OwnerId] = Lap;
        Result = new RaceResult { Winner = OwnerId, Laps = laps }; // expect: PCS0931
        Match.Finish();
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Race());
}
