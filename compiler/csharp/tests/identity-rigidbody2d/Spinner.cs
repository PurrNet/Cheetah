// A 2D body turned and pushed along its own axes, then turned by a torque: Unity's angles are degrees, the package's
// radians. A box of 2 kilograms a meter wide has an inertia of 2 * (1 + 1) / 12 = 1/3 about its center, where it is.

using PurrNet.Cheetah;
using UnityEngine;

public class Spinner : SimulatedIdentity
{
    public int ticks;
    public float rotation, spin;
    public Vector2 velocity, there, here, along;

    [Simulate]
    void Turn()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        ticks += 1;
        if (ticks == 1)
            rb.rotation = 90; // a quarter turn: its own x is the world's y
        else if (ticks == 2)
            rb.AddRelativeForce(Vector2.right * 2, ForceMode2D.Impulse); // along its own x, the world's y: 1 up
        else if (ticks == 3)
        {
            rb.linearVelocity = Vector2.zero;
            rb.AddTorque(1, ForceMode2D.Impulse); // 1 over an inertia of 1/3: 3 radians a second
        }
        else if (ticks == 4)
            rb.angularVelocity = 90; // a quarter turn a second
        else if (ticks == 5)
            rb.AddTorque(10); // over the tick: 10 * 0.02 * 3, 0.6 radians a second more
        else if (ticks == 6)
        {
            rb.angularVelocity = 0;
            rb.SetRotation(Quaternion.Euler(0, 0, 45));
        }
        else if (ticks == 7)
        {
            rb.rotation += 405; // a quarter turn again, and once around
            rb.rotation %= 360;
        }
    }

    [Simulate, After(PurrNet.Cheetah.Game.Box2D.PhysicsStages.Step)]
    void Watch()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        rotation = rb.rotation;
        spin = rb.angularVelocity;
        velocity = rb.linearVelocity;
        there = rb.GetRelativePoint(new Vector2(1, 0)); // a meter along its own x, in the world
        here = rb.GetPoint(rb.position + Vector2.up); // a meter up the world, in its own axes
        along = rb.GetRelativeVector(Vector2.right); // its own x, in the world
    }
}
