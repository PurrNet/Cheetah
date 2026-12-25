// A trigger: OnTriggerStay runs every tick the ball is in it, from the tick it came in, asleep or not, as PhysX sends it.

using PurrNet.Cheetah;
using UnityEngine;

public class Zone : SimulatedIdentity
{
    public int stays, byBall;

    [On<Events.Touched>]
    void OnTriggerStay(Collider other)
    {
        stays += 1;
        if (other.GetComponent<Ball>() != null)
            byBall += 1;
    }
}
