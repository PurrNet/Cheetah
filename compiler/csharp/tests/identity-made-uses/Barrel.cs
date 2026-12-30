using PurrNet.Cheetah;
using UnityEngine;

public class Barrel : SimulatedIdentity
{
    public int heat = 1;
    public int woke;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() => woke = heat;

    public void Heat(int by) => heat += by;
}
