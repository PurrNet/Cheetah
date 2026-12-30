// A [Local] field named on a line the match runs, refused at the line with where this machine runs it: read in an
// [On<T>] handler (an [On<T>, Local] one of the same event, or the line in a View), read where the line sets the match's own
// field (what the match decides kept in fields that aren't [Local]), set in a [Simulate] method (the line in a View),
// and named through `this` in a [Command]. A line that names it twice, or holds a line that does, is said once.

using PurrNet.Cheetah;
using UnityEngine;

public struct GameOver : IEvent { }

public class Keeper : SimulatedIdentity
{
    public int Score;
    public bool beat;
    [Local] int highScore;
    [Local] ushort sequence;

    void OnEnable() { highScore = PlayerPrefs.GetInt("HighScore", 0); }

    [On<GameOver>]
    void Over(GameOver e)
    {
        if (Score > highScore) // expect: PCS0585
        {
            highScore = Score;
        }
        if (Score > highScore) // expect: PCS0585
            beat = true;
    }

    [Simulate]
    void Tick()
    {
        Score += 1;
        if (Score == 3)
            highScore = 0; // expect: PCS0585
        if (Score == 4)
            sequence++; // expect: PCS0585
    }

    [Command, WithOwnership]
    void Restart()
    {
        Score = this.highScore; // expect: PCS0585
    }
}
