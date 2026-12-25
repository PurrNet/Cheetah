// A box on a floor, given 4 meters a second along x at its second tick and its own collider a material: the ice of its
// field where it's on ice, else the rubber, each made where its field is. What its collider meets others with, read
// back, and the ice's friction, read.

using PurrNet.Cheetah;
using UnityEngine;

public class Skater : SimulatedIdentity
{
    public PhysicsMaterial2D ice = new PhysicsMaterial2D { friction = 0 };
    public PhysicsMaterial2D rubber = new PhysicsMaterial2D("Rubber") { friction = 1, bounciness = 0.25f };
    public bool onIce;
    public int ticks;
    public float friction, bounciness, iceFriction;
    public Vector2 place;

    [Simulate]
    void Skate()
    {
        ticks += 1;
        var col = GetComponent<Collider2D>();
        if (ticks == 2)
        {
            col.sharedMaterial = onIce ? ice : rubber;
            GetComponent<PurrRigidbody2D>().linearVelocityX = 4;
        }
        friction = col.sharedMaterial.friction;
        bounciness = col.sharedMaterial.bounciness;
        iceFriction = ice.friction;
        place = GetComponent<PurrRigidbody2D>().position;
    }
}
