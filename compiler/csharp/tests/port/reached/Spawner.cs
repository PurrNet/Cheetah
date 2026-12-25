using UnityEngine;

// Counts what it spawns until the game is over, and scores each.
public class Spawner : MonoBehaviour
{
    public Board board;
    public int spawned;

    void Update()
    {
        if (Game.Instance.over)
            return;
        spawned += 1;
        board.score += 1;
        if (spawned >= 10)
            Game.Instance.over = true;
    }
}
