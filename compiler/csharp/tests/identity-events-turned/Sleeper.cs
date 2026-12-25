using PurrNet.Cheetah;
using UnityEngine;

// Turns its script off as it wakes: its Update stops, and the Bell still calls the method it subscribed, as C# does
public class Sleeper : SimulatedIdentity
{
    public Bell bell;
    public int heard;
    public int updates;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        bell.Rang += Count; // expect: PCS0938
        enabled = false;
    }

    [Simulate] public void OnTick()
    {
        updates++;
    }

    void Count(int tick)
    {
        heard++;
    }
}
