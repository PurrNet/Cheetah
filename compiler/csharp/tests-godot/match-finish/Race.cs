using PurrNet.Cheetah;

public struct Main : IScene { }

public partial class Race : SimulatedIdentity
{
    public int Remaining, Score;
    public PlayerID Winner, LastPlayer;

    [Simulate]
    void OnTick()
    {
        if (Remaining != 1) return;
        Winner = LastPlayer;
        Match.Finish();
        Score++;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Race());
}
