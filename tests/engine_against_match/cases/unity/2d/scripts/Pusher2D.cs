using PurrNet.Cheetah;
using UnityEngine;

// Pushes its own body from tick `from` to `until`. `how`: 0 Force, 1 Impulse
public class Pusher2D : SimulatedIdentity
{
    public Vector2 force, speed;
    public float torque, spin;
    public int from = 10, until = 10, how, ticks;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        speed = body.linearVelocity;
        spin = body.angularVelocity;
        if (ticks < from || ticks > until) return;
        if (how == 0) { body.AddForce(force); body.AddTorque(torque); }
        else { body.AddForce(force, ForceMode2D.Impulse); body.AddTorque(torque, ForceMode2D.Impulse); }
    }
}
