// ...and the object's 2D body, the Box2D package's.

using PurrNet.Cheetah;
using UnityEngine;

public class Hopper : SimulatedIdentity
{
    public float rising;

    [Simulate] void Hop(PurrRigidbody2D rb) { if (rb.linearVelocity.y == 0) rb.AddForce(Vector2.up, ForceMode2D.Impulse); }
    [Simulate] void Watch(PurrRigidbody2D rb) => rising = rb.linearVelocity.y;
}
