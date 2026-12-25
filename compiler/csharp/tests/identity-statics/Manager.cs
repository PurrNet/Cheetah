using PurrNet.Cheetah;
using UnityEngine;

// `Instance`: the one entity with the class. The static is a reference the match keeps, set by the first Manager
// spawned; the usual guard destroys a second one, as it does in Unity.
public class Manager : SimulatedIdentity
{
    public static Manager Instance { get; private set; }

    public int score;
    public bool over;
    public bool quits;
    // What a coroutine of another class adds through `Instance`, before its first wait and after (Herald.cs)
    public int heralded;

    [On<Events.EarlySpawned>]
    void Init(Events.EarlySpawned spawned)
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        DontDestroyOnLoad(gameObject); // Its entity leaves its scene: Scene.Keep
    }

    public void AddScore(int amount)
    {
        if (over) return;
        score += amount;
    }

    [Simulate]
    void Leave()
    {
        if (quits) Destroy(gameObject);
    }

    [On<Events.Destroyed>]
    void Gone(Events.Destroyed destroyed)
    {
        if (Instance == this) Instance = null;
    }
}
