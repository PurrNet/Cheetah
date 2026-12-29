using PurrNet.Cheetah;
using UnityEngine;

// A message that a class under this one has too: Unity runs that one in its place, unless it calls this one
// (Lantern.cs, Candle.cs)
public class Lamp : SimulatedIdentity
{
    public int lit;

    protected virtual void Awake()
    {
        transform.SetParent(null);
        DontDestroyOnLoad(gameObject);
    }

    [Simulate] void Tick() => lit++;
}
