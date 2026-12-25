using PurrNet.Cheetah;
using UnityEngine;

// Counts what it spawns until the game is over, and scores each.
public class Spawner : SimulatedIdentity
{
    public Board board;
    public int spawned;

    [Simulate]
    void OnTick()
    {
        if (Game.Instance.over)
            return;
        spawned += 1;
        board.score += 1;
        if (spawned >= 10)
            Game.Instance.over = true;
    }
}
