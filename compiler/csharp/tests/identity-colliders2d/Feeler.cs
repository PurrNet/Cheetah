// What a collider is made of, read: a trigger of its scene's friction and bounciness, its own, and the Blinker's, which
// an overlap finds, solid and of the Box2D package's defaults.

using PurrNet.Cheetah;
using UnityEngine;

public class Feeler : SimulatedIdentity
{
    public bool asked, trigger, blinkerTrigger;
    public float friction, bounciness, blinkerFriction, blinkerBounciness;

    [Simulate]
    void Feel()
    {
        var blinker = Physics2D.OverlapPoint(new Vector2(10, 0));
        if (asked || blinker == null)
            return;
        asked = true;
        var own = GetComponent<Collider2D>();
        trigger = own.isTrigger;
        friction = own.friction;
        bounciness = own.bounciness;
        blinkerTrigger = blinker.isTrigger;
        blinkerFriction = blinker.friction;
        blinkerBounciness = blinker.bounciness;
    }
}
