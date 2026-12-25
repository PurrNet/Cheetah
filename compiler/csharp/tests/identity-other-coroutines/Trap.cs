using PurrNet.Cheetah;
using UnityEngine;

// Hurts the fighter it names, whose methods start coroutines that take its fields and its Transform
public class Trap : SimulatedIdentity
{
    public Fighter fighter;
    public int age, fallsSeen;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            fighter.Hurt(120); // expect: PCS0938
            // The coroutine ran to its first `yield` inside the call
            fallsSeen = fighter.falls; // expect: PCS0902
        }
        if (age == 4) fighter.StartCoroutine(fighter.Respawn()); // expect: PCS0915
        if (age == 7) fighter.Look();
        if (age == 7) fighter.StartCoroutine(fighter.Looking()); // expect: PCS0915
        // ...and it goes on without this object
        if (age == 8)
        {
            fighter.Hurt(200);
            Destroy(gameObject);
        }
    }
}
