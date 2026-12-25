using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Spawns : SimulatedIdentity
{
    public int left;
    public ParticleSystem sparks;

    // Rider.Ride needs a Body
    [Simulate]
    void Alone() => Spawn(new Rider()); // expect: PCS0505

    [Simulate]
    void Kept()
    {
        var body = new Body(); // expect: PCS0503
        left -= 1;
    }

    [Simulate]
    void Again() => Spawn(this); // expect: PCS0523

    [Simulate]
    void Unitys() => Spawn(new Spawns { sparks = null }); // expect: PCS0510
}
