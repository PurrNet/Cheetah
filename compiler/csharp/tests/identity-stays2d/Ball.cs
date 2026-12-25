// A ball resting on the floor inside the zone: OnTriggerStay2D of the zone and OnCollisionStay2D of the floor, each
// while it is awake.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity
{
    public int triggers, floors;

    [On<Events.Touched2D>]
    void OnTriggerStay2D(Collider2D other) => triggers += 1;

    [On<Events.Touched2D>]
    void OnCollisionStay2D(Collision2D collision) => floors += 1;
}
