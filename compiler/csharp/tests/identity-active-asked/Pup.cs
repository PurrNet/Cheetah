using PurrNet.Cheetah;
using UnityEngine;

public class Pup : SimulatedIdentity
{
    public int ticks, under;

    [Simulate]
    void Tick()
    {
        if (gameObject.activeSelf)
            ticks++;
        under = transform.childCount;
    }
}
