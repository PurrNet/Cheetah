using PurrNet.Cheetah;
using UnityEngine;

// Hands a Miner its Drill later on
public class Outfitter : SimulatedIdentity
{
    public Miner miner;

    [Simulate]
    void Fit()
    {
        if (miner != null) miner.gameObject.AddComponent<Drill>();
    }
}
