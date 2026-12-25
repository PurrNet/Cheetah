using PurrNet;
using PurrNet.Cheetah;
using Clock = PurrNet.Cheetah.Match;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Scoring
{
    public static int Finish(int score) => score + 1;
}

public class Race : SimulatedIdentity
{
    public int remaining, score;
    public PlayerID winner, lastPlayer;

    [Simulate]
    void OnTick()
    {
        if (remaining == 1)
        {
            winner = lastPlayer;
            Match.Finish();
            score = Scoring.Finish(score);
        }
        if (remaining == 0) Draw();
    }

    void Draw() => Clock.Finish();

    [On<Events.PlayerLeft>]
    void Left(Events.PlayerLeft left)
    {
        if (left.player == lastPlayer) Finish();
    }

    [Command]
    public void Claim([Sender] PlayerID sender = default)
    {
        if (remaining == 1 && sender == lastPlayer) Match.Finish();
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Match.Spawn(new Race());
}
