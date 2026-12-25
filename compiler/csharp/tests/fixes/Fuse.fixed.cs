using PurrNet.Cheetah;
using UnityEngine;

// An unmarked `Update` that destroys its entity's object, which plain C# can't: the fix writes it as the simulation's
// tick at once
public class Fuse : SimulatedIdentity
{
    public float left = 3;

    [Simulate]
    void OnTick()
    {
        if (left <= 0) Destroy(gameObject);
    }
}
