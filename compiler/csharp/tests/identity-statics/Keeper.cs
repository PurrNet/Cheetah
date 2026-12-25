// `Instance = this;` in an `Awake` that is marked: a line of the simulation's own, lowered as written with its guard,
// as `Instance = null;` in a marked `OnDestroy` is. Nothing is written for them besides.

using PurrNet.Cheetah;
using UnityEngine;

public class Keeper : SimulatedIdentity
{
    public static Keeper Instance { get; private set; }
    public int score;
    public int life;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        if (Instance != null && Instance != this)
        {
            Destroy(gameObject);
            return;
        }
        Instance = this;
        DontDestroyOnLoad(gameObject);                       // Scene.Keep, as Unity keeps it
    }

    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e)
    {
        if (Instance == this) Instance = null;
    }

    [Simulate] public void OnTick()
    {
        life--;
        if (life == 0) Destroy(gameObject);
    }

    public void AddScore(int amount) => score += amount;
}
