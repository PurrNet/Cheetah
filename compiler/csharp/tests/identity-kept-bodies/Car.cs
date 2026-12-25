// A Rigidbody kept in a field from the object's own GetComponent, in Awake, as Unity's tutorials keep one: every use of
// the field is the entity's own body, which the method is handed, and the line that keeps it is plain C#'s. Each tick
// it reads the speed the last step left, holds it to 2.5 with the line Unity's own speed limit takes, and pushes it on
// by 1 along z: 0, 1, 2, 3, then 3.5 each tick from there (2.5 and the push).

using PurrNet.Cheetah;
using UnityEngine;

public class Car : SimulatedIdentity
{
    public int ticks;
    public Vector3 moving, place;
    PurrRigidbody rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        moving = rb.linearVelocity;
        if (rb.linearVelocity.magnitude > 2.5f)
            rb.linearVelocity = rb.linearVelocity.normalized * 2.5f;
        rb.AddForce(Vector3.forward, ForceMode.VelocityChange);
    }

    // ...and through `this`, after the step: where this tick's step left it
    [Simulate, After(PurrNet.Cheetah.Game.Box3D.PhysicsStages.Step)]
    void Watch() => place = this.rb.position;
}
