// A Rigidbody kept in a field from the object's own GetComponent: the entity's own body. Kick pushes it up at once by
// `by` (a 2 kilogram ball: `by` / 2 meters a second, which the step after has), and Rising reads how fast it goes up.
// Both are called by a Kicker, for this ball: what they use of the body is the ball's.

using PurrNet.Cheetah;
using UnityEngine;

public class Ball : SimulatedIdentity, IKickable
{
    public int kicks;
    PurrRigidbody rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
    }

    public void Kick(float by)
    {
        kicks += 1;
        rb.AddForce(Vector3.up * by, ForceMode.Impulse);
    }

    public float Rising() => rb.linearVelocity.y;
}
