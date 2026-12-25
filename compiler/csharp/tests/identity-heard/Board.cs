using PurrNet.Cheetah;

public class Board : SimulatedIdentity
{
    public int players;
    [Local] public float flash; // What this machine shows
    [Local] public int shown;

    [On<Events.PlayerJoined>]
    void Join(Events.PlayerJoined joined) => players += 1;

    // This machine's: each Board's own fields that are this machine's, changed where they are
    [On<Events.PlayerJoined>, Local]
    void ShowJoin(Events.PlayerJoined joined) => flash = 0.5f;

    [On<Events.PlayerLeft>, Local]
    void ShowLeft(Events.PlayerLeft left, in Score score)
    {
        if (players == 0) return; // expect: PCS0925
        shown = players + score.heard;
    }
}
