// Unity's four ways to push a body (ForceMode), a tick apart, on a body of 2 kilograms with no gravity. What a tick
// reads of the velocity is what the step before it made of the last push: a method that changes a Rigidbody runs
// before the physics' step, as FixedUpdate runs before PhysX's, so its push is in its own tick's step.

using PurrNet.Cheetah;
using UnityEngine;

public class Kicker : SimulatedIdentity
{
    public int ticks;
    public Vector3 before, after;

    [Simulate]
    void Kick()
    {
        var rb = GetComponent<PurrRigidbody>();
        ticks += 1;
        before = rb.linearVelocity;
        if (ticks == 1)
            rb.AddForce(Vector3.up * 2, ForceMode.Impulse); // 2 over 2 kilograms: 1 up
        else if (ticks == 2)
            rb.AddForce(0, 0, 3, ForceMode.VelocityChange); // 3 along z, whatever the mass
        else if (ticks == 3)
            rb.AddForce(Vector3.right * 50); // a force over the tick: 50 * 0.02 / 2, 0.5 along x
        else if (ticks == 4)
            rb.AddForce(Vector3.right * 25, ForceMode.Acceleration); // 25 * 0.02, 0.5 along x, whatever the mass
        else if (ticks == 5)
            rb.linearVelocity = new Vector3(0, 0, 1);
    }

    // One that says where it runs is left there: after the step, it reads what this tick's step made
    [Simulate, After(PurrNet.Cheetah.Game.Box3D.PhysicsStages.Step)]
    void Watch() => after = GetComponent<PurrRigidbody>().linearVelocity;
}
