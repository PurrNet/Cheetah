// ...and Unity's own Rigidbody2D and 2D joints, the same way: the match's are PurrRigidbody2D and the package's 2D
// joints, which the simulation's code doesn't reach yet.

using PurrNet.Cheetah;
using UnityEngine;

public class Own2D : SimulatedIdentity
{
    public Rigidbody2D flat; // expect: PCS0533
    public HingeJoint2D door; // expect: PCS0533
    public float mass;

    [Simulate]
    void Fields()
    {
        flat.AddForce(Vector2.up);
        mass = flat.mass;
        door.useMotor = true;
        Rigidbody2D none = null; // expect: PCS0533
        var mine = GetComponent<Rigidbody2D>(); // expect: PCS0510
        mine.gravityScale = 0;
        if (mine == null) mass = 0;
        var hinge = GetComponent<HingeJoint2D>(); // expect: PCS0510
        // (a kind the package has none of)
        var held = GetComponent<TargetJoint2D>(); // expect: PCS0510
    }

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        mass = collision.rigidbody.mass; // expect: PCS0533
        mass = collision.GetContact(0).rigidbody.mass; // expect: PCS0533
        mass = collision.collider.attachedRigidbody.mass; // expect: PCS0533
        // (this object's own, as a touch names it)
        mass = collision.otherRigidbody.mass; // expect: PCS0533
    }

    [Simulate]
    void Rays()
    {
        RaycastHit2D hit = Physics2D.Raycast(Vector2.zero, Vector2.down);
        if (hit.rigidbody != null) mass = 1; // expect: PCS0533
    }
}
