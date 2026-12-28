using System;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public struct Fuse
{
    public int left;

    public void Tick(SimulatedIdentity owner)
    {
        if (--left > 0) return;
        UnityEngine.Object.Destroy(owner); // expect: PCS0512
    }

    [Simulate]
    void Burn() => left--; // expect: PCS0039
}

public class Bomb : SimulatedIdentity
{
    public Fuse fuse;

    [Simulate]
    void Step() => fuse.Tick(this);
}
