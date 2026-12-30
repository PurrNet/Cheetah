// A 2D body made Kinematic, which moves by its velocity and takes no push, as Unity's 2D one does; made Dynamic again
// (Unity 6 marks isKinematic obsolete, and game code still writes it) with gravity; given damping; put to sleep and
// woken; its modes set, which the run test reads of the Body; frozen along x as it's sent along it, which it doesn't go;
// taken out of the physics as it's sent up, and back in going so.

using PurrNet.Cheetah;
using UnityEngine;

public class Switches : SimulatedIdentity
{
    public int ticks;
    public bool kinematic, dynamic, asleep, simulated;
    public float damping;
    public Vector2 velocity;
    public int frozen;

    [Simulate]
    void Switch()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        ticks += 1;
        if (ticks == 1)
        {
            rb.bodyType = RigidbodyType2D.Kinematic;
            rb.linearVelocity = Vector2.right; // a Kinematic body moves by its velocity: a meter a second
        }
        else if (ticks == 2)
            rb.AddForce(Vector2.up * 10, ForceMode2D.Impulse); // which a Kinematic body doesn't take
        else if (ticks == 3)
        {
#pragma warning disable CS0618
            rb.isKinematic = false; // Dynamic, going on at the speed it had
#pragma warning restore CS0618
            rb.gravityScale = 1; // the package's gravity, 10 down: 0.2 a tick
        }
        else if (ticks == 4)
        {
            rb.gravityScale = 0;
            rb.linearDamping = 0.5f; // a little slower each substep: 1 / (1 + 0.005 * 0.5)
        }
        else if (ticks == 5)
            rb.Sleep(); // still, as Unity's 2D body is put to sleep
        else if (ticks == 6)
            rb.WakeUp(); // and still once it's woken
        else if (ticks == 7)
        {
            rb.collisionDetectionMode = CollisionDetectionMode2D.Continuous;
            rb.constraints = RigidbodyConstraints2D.FreezeRotation;
            rb.sleepMode = RigidbodySleepMode2D.NeverSleep;
        }
        else if (ticks == 8)
        {
            rb.constraints |= RigidbodyConstraints2D.FreezePositionX;
            rb.linearVelocity = new Vector2(1, 0); // which it doesn't go along x, frozen there
        }
        else if (ticks == 9)
        {
            rb.simulated = false;
            rb.constraints = RigidbodyConstraints2D.None;
            rb.linearVelocity = new Vector2(0, 1); // kept while it's out
        }
        else if (ticks == 11)
            rb.simulated = ticks > 0; // and back, going so
        else if (ticks == 12)
        {
            rb.bodyType = RigidbodyType2D.Static;
            rb.bodyType = default; // Dynamic, which is Unity's 0
        }
        else if (ticks == 13)
        {
            rb.bodyType = RigidbodyType2D.Static;
            rb.bodyType = new RigidbodyType2D();
        }
    }

    [Simulate, After(PurrNet.Cheetah.Game.Box2D.PhysicsStages.Step)]
    void Watch()
    {
        var rb = GetComponent<PurrRigidbody2D>();
#pragma warning disable CS0618
        kinematic = rb.isKinematic;
#pragma warning restore CS0618
        dynamic = rb.bodyType == RigidbodyType2D.Dynamic;
        asleep = rb.IsSleeping();
        damping = rb.linearDamping;
        velocity = rb.linearVelocity;
        frozen = (int)rb.constraints;
        simulated = rb.simulated;
    }
}
