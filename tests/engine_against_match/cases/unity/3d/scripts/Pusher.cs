using PurrNet.Cheetah;
using UnityEngine;

// Pushes its own body from tick `from` to `until`. `how`: 0 Force, 1 Impulse, 2 Acceleration, 3 VelocityChange
public class Pusher : SimulatedIdentity
{
    public Vector3 force, torque;
    public int from = 10, until = 10, how, ticks;
    public Vector3 speed, spin;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        speed = body.linearVelocity;
        spin = body.angularVelocity;
        if (ticks < from || ticks > until) return;
        if (how == 0) { body.AddForce(force); body.AddTorque(torque); }
        else if (how == 1) { body.AddForce(force, ForceMode.Impulse); body.AddTorque(torque, ForceMode.Impulse); }
        else if (how == 2) { body.AddForce(force, ForceMode.Acceleration); body.AddTorque(torque, ForceMode.Acceleration); }
        else { body.AddForce(force, ForceMode.VelocityChange); body.AddTorque(torque, ForceMode.VelocityChange); }
    }
}
