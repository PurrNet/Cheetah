using PurrNet.Cheetah;
using UnityEngine;

// Drops through the one-way platform it stands on for a while: a common trick, its effector turned round
public class Dropper2D : SimulatedIdentity
{
    public GameObject platform;
    public int when = 40, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) Physics2D.IgnoreCollision(GetComponent<Collider2D>(), platform.GetComponent<Collider2D>(), true);
        if (ticks == when + 25) Physics2D.IgnoreCollision(GetComponent<Collider2D>(), platform.GetComponent<Collider2D>(), false);
    }
}
