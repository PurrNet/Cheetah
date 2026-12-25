// A [Local] field where this machine runs it, as PCS0585 says to write it: a best score kept from PlayerPrefs in an
// OnEnable with no mark, compared and saved in an [On<T>, Local] handler of the event the match sends with the score on
// it, and set in a View a [Simulate] method writes where it stands. The match keeps `Score` alone; the [Local] fields
// are no part of it.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "A [Local] field where this machine runs it", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct GameOver : IEvent { public int score; }

public partial class Keeper : SimulatedIdentity
{
    public int Score;
    [Local] int highScore;
    [Local] int shown;

    void OnEnable() { highScore = PlayerPrefs.GetInt("HighScore", 0); }

    [On<GameOver>, Local]
    void OnGameOver(GameOver e)
    {
        if (e.score > highScore)
        {
            highScore = e.score;
            PlayerPrefs.SetInt("HighScore", highScore);
        }
    }

    [Simulate]
    void Tick()
    {
        Score += 1;
        if (Score % 10 == 0)
            View(() => shown = Score);
        if (Score == 100)
            Send(new GameOver { score = Score });
    }
}
