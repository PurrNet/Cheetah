// A collider of any of Box2D's shapes moved at its fifth tick a meter up from where its Offset was, through a local.

using PurrNet.Cheetah;
using UnityEngine;

public class Shifter : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Shift()
    {
        ticks += 1;
        if (ticks != 5)
            return;
        var own = GetComponent<Collider2D>();
        var was = own.offset;
        own.offset = was + Vector2.up;
    }
}
