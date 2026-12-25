// What holds through a reference whose entity is not, or is no longer, its class,
// run: compiler/tests/e2e/identity_typed_run_test.c ticks the Purr this lowers to
// and holds every number below. `real` is an Enemy with a Body. `fake` is an entity with a Body and no Enemy, taken
// for one by `GetComponent<Enemy>()` (C# has null there). `gone` is an Enemy with a Body that loses its Enemy at its
// third tick. `whatever` is the fake's entity as a GameObject, which says nothing of what its entity has.

using PurrNet.Cheetah;
using UnityEngine;

public class Probe : SimulatedIdentity
{
    public Enemy real, fake, gone;
    public GameObject whatever;
    public int ticks;
    public int isReal, isFake, isGone;
    public int health, fakeHealth, goneHealth;
    public int mass, fakeMass, goneMass, whateverMass;

    // A test is whether there is such an entity with the class now; a read of the class, and of anything else of
    // the entity through the reference, is nothing where there is none
    [Simulate]
    void Reads()
    {
        ticks++;
        isReal = real != null ? 1 : 0;
        isFake = fake != null ? 1 : 0;
        isGone = gone != null ? 1 : 0;
        health = real.health; // expect: PCS0938
        fakeHealth = fake.health; // expect: PCS0938
        goneHealth = gone.health; // expect: PCS0938
        mass = real.GetComponent<Body>().mass; // expect: PCS0938
        fakeMass = fake.GetComponent<Body>().mass; // expect: PCS0938
        goneMass = gone.GetComponent<Body>().mass; // expect: PCS0938
        whateverMass = whatever.GetComponent<Body>().mass; // expect: PCS0938
    }

    // A change through the reference is made for an entity that has the class, and not made for one that hasn't
    [Simulate]
    void Changes()
    {
        real.GetComponent<Body>().mass += 1; // expect: PCS0938
        fake.GetComponent<Body>().mass += 1; // expect: PCS0938
        gone.GetComponent<Body>().mass += 1; // expect: PCS0938
    }

    // Destroy through the reference destroys an Enemy, and nothing that isn't one; the GameObject destroys whatever
    // is there
    [Simulate]
    void Ends()
    {
        if (ticks == 6) Destroy(fake.gameObject); // expect: PCS0938
        if (ticks == 6) Destroy(gone.gameObject); // expect: PCS0938
        if (ticks == 8) Destroy(whatever);
        if (ticks == 8) Destroy(real.gameObject); // expect: PCS0938
    }
}
