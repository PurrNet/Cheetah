using PurrNet;
using PurrNet.Cheetah;

public struct RaceResult { public PlayerID winner; }

public class Race : SimulatedIdentity
{
    [MatchResult] public static RaceResult result; // expect: PCS0612
    public bool won;

    [Simulate]
    void Run() => won = result.winner == owner;
}
