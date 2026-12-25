// A Rigidbody2D kept in a field from the object's own GetComponent, in Awake, as Unity's 2D tutorials keep one (a
// platformer's player): every use of the field is the entity's own body, which the method is handed, and the line that
// keeps it is plain C#'s. Each tick it reads the speed the last step left, holds it to 2.5 with the line Unity's own
// speed limit takes, and pushes it on by 1 along x (an impulse of 2 on a body of 2 kilograms, a box a meter wide of
// density 2): 0, 1, 2, 3, then 3.5 each tick from there (2.5 and the push).

using PurrNet.Cheetah;
using UnityEngine;

public class Runner : SimulatedIdentity
{
    public int ticks;
    public Vector2 moving, place;
    public bool own;
    PurrRigidbody2D rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        moving = rb.velocity;
        if (rb.velocity.magnitude > 2.5f)
            rb.velocity = rb.velocity.normalized * 2.5f;
        rb.AddForce(Vector2.right * 2, ForceMode2D.Impulse);
    }

    // ...and through `this`, after the step: where this tick's step left it
    [Simulate, After(PurrNet.Cheetah.Game.Box2D.PhysicsStages.Step)]
    void Watch() => place = this.rb.position;

    // The nearest body from this object up is its own
    [Simulate]
    void Above() => own = GetComponentInParent<PurrRigidbody2D>() == rb;
}
