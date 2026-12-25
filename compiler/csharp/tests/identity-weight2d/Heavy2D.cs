// Its own body's mass and inertia, read and set, through a field it keeps the body in (as
// Unity's numbers are):
//
// - in its first tick, before Box2D has the body, it reads the Weight's mass, 4, and its box's inertia made as heavy,
//   two thirds; in its second, the same, as Box2D has them;
// - on its fifth it's set to weigh 8, which makes its inertia four thirds at once, and an impulse of (8, 0) moves it at
//   1 m/s;
// - on its tenth its inertia is set to 2, and a turn of 1 then turns it half a radian a second, from its eleventh;
// - on its fifteenth a mass that isn't a number and an infinite inertia change nothing; a mass of -3 is a ten-thousandth
//   of a kilogram, one of two million a million; an inertia of 0 a ten-thousandth, and a mass halved and an inertia
//   doubled are halved and doubled;
// - on its twentieth its turn is locked, and its inertia, set, is still read; on its twenty-fifth it's made Kinematic,
//   and its mass is still read and its inertia none.

using PurrNet.Cheetah;
using UnityEngine;

public class Heavy2D : SimulatedIdentity
{
    public int ticks;
    public float firstMass, firstInertia, secondMass, secondInertia, heavierInertia;
    public float spin;
    public Vector2 velocity;
    public float nanMass, infiniteInertia, negativeMass, hugeMass, zeroInertia, halvedMass, doubledInertia;
    public float lockedInertia, kinematicMass, kinematicInertia;
    public float zero; // A NaN and an infinity made as the game runs: the simulation holds no such constant
    private PurrRigidbody2D rb;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        rb = GetComponent<PurrRigidbody2D>();
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 1)
        {
            firstMass = rb.mass;
            firstInertia = rb.inertia;
        }
        if (ticks == 2)
        {
            secondMass = rb.mass;
            secondInertia = rb.inertia;
        }
        if (ticks == 5)
        {
            rb.mass = 8;
            heavierInertia = rb.inertia;
            rb.AddForce(new Vector2(8, 0), ForceMode2D.Impulse);
        }
        if (ticks == 6)
            velocity = rb.velocity;
        if (ticks == 10)
        {
            rb.inertia = 2;
            rb.AddTorque(1, ForceMode2D.Impulse);
        }
        if (ticks == 11)
            spin = rb.angularVelocity * Mathf.Deg2Rad;
        if (ticks == 15)
            Odd();
        if (ticks == 20)
        {
            rb.freezeRotation = true;
            lockedInertia = rb.inertia;
        }
        if (ticks == 25)
        {
            rb.bodyType = RigidbodyType2D.Kinematic;
            kinematicMass = rb.mass;
            kinematicInertia = rb.inertia;
        }
    }

    void Odd()
    {
        rb.mass = zero / zero;
        nanMass = rb.mass;
        rb.inertia = 1 / zero;
        infiniteInertia = rb.inertia;
        rb.mass = -3;
        negativeMass = rb.mass;
        rb.mass = 2000000;
        hugeMass = rb.mass;
        rb.inertia = 0;
        zeroInertia = rb.inertia;
        rb.mass = 8;
        rb.mass /= 2;
        halvedMass = rb.mass;
        rb.inertia = 2;
        rb.inertia *= 2;
        doubledInertia = rb.inertia;
    }
}
