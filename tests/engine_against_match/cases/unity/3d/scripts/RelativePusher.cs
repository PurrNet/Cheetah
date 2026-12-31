using PurrNet.Cheetah;
using UnityEngine;

// Pushes its own body in its own directions
public class RelativePusher : SimulatedIdentity
{
    public Vector3 force, torque;
    public int from = 10, until = 10, ticks;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks < from || ticks > until) return;
        body.AddRelativeForce(force);
        body.AddRelativeTorque(torque);
    }
}
