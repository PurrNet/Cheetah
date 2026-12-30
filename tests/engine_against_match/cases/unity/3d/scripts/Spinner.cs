using PurrNet.Cheetah;
using UnityEngine;

// Sets its body's speed and turn, once at `when` or each tick from then on
public class Spinner : SimulatedIdentity
{
    public Vector3 speed, spin;
    public int when = 1, ticks;
    public bool always;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks != when && !(always && ticks > when)) return;
        body.linearVelocity = speed;
        body.angularVelocity = spin;
    }
}
