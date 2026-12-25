// Unity's two ways to push a 2D body (ForceMode2D), along a vector and along an axis, a tick apart, on a body of 2
// kilograms with no gravity; then its velocity set whole and by a part. What a tick reads of the velocity is what the
// step before it made of the last push: a method that changes a PurrRigidbody2D runs before the physics' step, as
// FixedUpdate runs before Unity's 2D physics', so its push is in its own tick's step.

using PurrNet.Cheetah;
using UnityEngine;

public class Kicker : SimulatedIdentity
{
    public int ticks;
    public Vector2 before, after;

    [Simulate]
    void Kick()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        ticks += 1;
        before = rb.linearVelocity;
        if (ticks == 1)
            rb.AddForce(Vector2.up * 2, ForceMode2D.Impulse); // 2 over 2 kilograms: 1 up
        else if (ticks == 2)
            rb.AddForceX(3, ForceMode2D.Impulse); // 1.5 along x
        else if (ticks == 3)
            rb.AddForce(Vector2.right * 50); // a force over the tick: 50 * 0.02 / 2, 0.5 along x
        else if (ticks == 4)
            rb.AddForceY(-25); // -25 * 0.02 / 2, 0.25 down
        else if (ticks == 5)
            rb.linearVelocity = new Vector2(0, 0.5f);
        else if (ticks == 6)
            rb.linearVelocityX = 1;
    }

    // One that says where it runs is left there: after the step, it reads what this tick's step made
    [Simulate, After(PurrNet.Cheetah.Game.Box2D.PhysicsStages.Step)]
    void Watch() => after = GetComponent<PurrRigidbody2D>().linearVelocity;
}
