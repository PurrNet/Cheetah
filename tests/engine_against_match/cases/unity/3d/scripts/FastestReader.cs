using PurrNet.Cheetah;
using UnityEngine;

// A body's own top speed
public class FastestReader : SimulatedIdentity
{
    public float fastest;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate() { fastest = body.maxLinearVelocity; }
}
