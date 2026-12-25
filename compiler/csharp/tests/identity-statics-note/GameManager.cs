using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class GameManager : SimulatedIdentity
{
    public static GameManager Instance { get; private set; }   // GameManagerStatics.Instance, an Entity<GameManager>
    public int score;

    void Awake()                                  // Unity's message: plain C#, run by Unity on each machine, as written
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        DontDestroyOnLoad(gameObject);
    }

    public void AddScore(int amount) => score += amount;
}
