// A post a tether is hinged to (Tether.cs): the second is destroyed at its tenth tick.

using PurrNet.Cheetah;
using UnityEngine;

public class Post : SimulatedIdentity
{
    public bool second;
    public int ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (second && ticks == 10)
            Destroy(gameObject);
    }
}
