using PurrNet.Cheetah;
using UnityEngine;

// Hits its own body once, at a point of the world
public class PointPusher : SimulatedIdentity
{
    public Vector3 force, at;
    public int when = 10, ticks;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) body.AddForceAtPosition(force, at, ForceMode.Impulse);
    }
}
