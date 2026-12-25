// A Rigidbody2D kept in a field from the object's own GetComponent: the entity's own body. Kick pushes it up at once
// by `by` (a 2 kilogram ball: `by` / 2 meters a second, which the step after has), and Rising reads how fast it goes
// up. Both are called by a Kicker, for this ball: what they use of the body is the ball's.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity, IKickable
{
    public int kicks;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    public void Kick(float by)
    {
        kicks += 1;
        rb.AddForce(Vector2.up * by, ForceMode2D.Impulse);
    }

    public float Rising() => rb.linearVelocity.y;
}
