// A trigger: OnTriggerStay2D runs every tick the ball is in it, from the tick after it came in, while the ball is
// awake, as Unity's 2D physics sends it.

using PurrNet.Cheetah;
using UnityEngine;

public class Zone : SimulatedIdentity
{
    public int stays, byBall;

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other)
    {
        stays += 1;
        if (other.GetComponent<Ball>() != null)
            byBall += 1;
    }
}
