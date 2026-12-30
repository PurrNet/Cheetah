using PurrNet.Cheetah;
using UnityEngine;

// Turns its body's collisions off at a tick
public class Undetected : SimulatedIdentity
{
    public int when = 30, ticks;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) body.detectCollisions = false;
    }
}
