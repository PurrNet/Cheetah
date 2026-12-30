using PurrNet.Cheetah;
using UnityEngine;

// A manager that is a child in the file (of a prefab that holds them all, say), kept by a method the simulation runs:
// its entity comes out from under its parent, and then leaves its scene. Both lines are lowered as they are written
public class Steward : SimulatedIdentity
{
    public int score;

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned spawned)
    {
        transform.SetParent(null);
        DontDestroyOnLoad(gameObject);
    }

    [Simulate] void Tick() => score++;
}
