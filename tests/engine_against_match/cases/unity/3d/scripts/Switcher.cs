using PurrNet.Cheetah;
using UnityEngine;

// Changes what its body is as it goes
public class Switcher : SimulatedIdentity
{
    public int when = 25, back = 100000, ticks;
    public bool kinematic, gravity, freeze;
    public float mass, drag = -1;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when)
        {
            if (kinematic) body.isKinematic = !body.isKinematic;
            if (gravity) body.useGravity = !body.useGravity;
            if (freeze) body.constraints = RigidbodyConstraints.FreezeAll;
            if (mass > 0) body.mass = mass;
            if (drag >= 0) body.linearDamping = drag;
        }
        if (ticks == back)
        {
            if (kinematic) body.isKinematic = !body.isKinematic;
            if (gravity) body.useGravity = !body.useGravity;
            if (freeze) body.constraints = RigidbodyConstraints.None;
        }
    }
}
