using PurrNet.Cheetah;
using UnityEngine;

public class Follow : SimulatedIdentity
{
    public Mover target;

    [Simulate]
    void LateUpdate()
    {
        if (target != null)
            target.x -= 1;
    }
}
