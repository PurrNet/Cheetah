// A solid box under a walker, the ground check of the brief: grounded while it stands, counted as it lands, with the
// points it touched with and how fast the walker came down, which are the walker's body's (its Collision2D's), and the
// hard landings the physics calls a Hit.

using PurrNet.Cheetah;
using UnityEngine;

public class Feet : SimulatedIdentity
{
    public bool grounded;
    public int landings, points, hits;
    public float speed;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        grounded = true;
        landings += 1;
        if (landings == 1)
        {
            points = collision.contactCount;
            speed = collision.relativeVelocity.magnitude;
        }
    }

    [On<Events.Parted2D>]
    void OnCollisionExit2D(Collision2D collision) => grounded = false;

    [On<Events.Hit2D>]
    void OnHit(Events.Hit2D hit) => hits += 1;
}
