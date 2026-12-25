// Another object's body weighed: on its third tick it finds the box at x 30 (Physics2D.OverlapPoint) and reads its
// mass, 2, and inertia, a third, through the collider's attachedRigidbody; it sets its mass to 6 and its inertia to a
// half, which the box's step has from that tick, and a turn of 1 at once turns it 2 rad/s; and it reads them again.

using PurrNet.Cheetah;
using UnityEngine;

public class Weigher2D : SimulatedIdentity
{
    public int ticks;
    public float otherMass, otherInertia, setMass, setInertia;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks != 3)
            return;
        var found = Physics2D.OverlapPoint(new Vector2(30, 0));
        if (found == null)
            return;
        var other = found.GetComponentInParent<PurrRigidbody2D>();
        otherMass = other.mass; // expect: PCS0902 PCS0938
        otherInertia = other.inertia; // expect: PCS0902
        other.mass = 6;
        other.inertia = 0.5f;
        other.AddTorque(1, ForceMode2D.Impulse);
    }

    [Simulate]
    void Later()
    {
        if (ticks != 4)
            return;
        var other = Physics2D.OverlapPoint(new Vector2(30, 0)).GetComponentInParent<PurrRigidbody2D>();
        setMass = other.mass; // expect: PCS0938
        setInertia = other.inertia;
    }
}
