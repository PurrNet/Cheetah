// A Rigidbody's constraints set and read from code, as Unity's: the locks of the world's axes, which the package keeps
// in the body's BodySettings and its solver holds from the step after the set. The box starts at (0, 5, 0), falling.
//
// - Tick 1 reads none, and locks y and every turn: the push of (1, 2, 0) and the spin of 5 about y leave it going 1
//   along x, at y 5, not turned.
// - Tick 2 to 10 read 116 (Freeze Position Y and Freeze Rotation) and `freezeRotation` true.
// - Tick 10 frees the turns and locks x too: 6. It stops where tick 9 left it, at 0.18.
// - Tick 11 frees y: 2. It falls, 0.2 a second faster each tick.
// - From tick 20 the constraints are `bits`, any number the test gives: only Unity's six locks are read back.

using PurrNet.Cheetah;
using UnityEngine;

public class Freezer : SimulatedIdentity
{
    public int ticks, constraints, bits;
    public bool frozen, xLocked;
    public Vector3 place, moving;
    PurrRigidbody rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        constraints = (int)rb.constraints;
        frozen = rb.freezeRotation;
        xLocked = (rb.constraints & RigidbodyConstraints.FreezePositionX) != 0;
        if (ticks == 1)
        {
            rb.constraints = RigidbodyConstraints.FreezePositionY | RigidbodyConstraints.FreezeRotation;
            rb.AddForce(new Vector3(1, 2, 0), ForceMode.VelocityChange);
            rb.AddTorque(Vector3.up * 5, ForceMode.VelocityChange);
        }
        else if (ticks == 10)
        {
            rb.freezeRotation = false;
            rb.constraints |= RigidbodyConstraints.FreezePositionX;
        }
        else if (ticks == 11)
            rb.constraints &= ~RigidbodyConstraints.FreezePositionY;
        else if (ticks >= 20)
            rb.constraints = (RigidbodyConstraints)bits;
    }

    // After the step: where this tick's step left it
    [Simulate, After(PurrNet.Cheetah.Game.Box3D.PhysicsStages.Step)]
    void Watch()
    {
        place = rb.position;
        moving = rb.linearVelocity;
    }
}
