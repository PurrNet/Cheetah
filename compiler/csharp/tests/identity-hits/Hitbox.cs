// A trigger on a child of a Rigidbody's object, a sword's edge: what passes through it and has Health takes 10, as
// Unity's PhysX sends OnTriggerEnter to the trigger collider's object as well as to the Rigidbody's.

using PurrNet.Cheetah;
using UnityEngine;

public class Hitbox : SimulatedIdentity
{
    public int entered, left;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        entered += 1;
        var health = other.GetComponent<Health>();
        if (health != null)
            health.TakeDamage(10);
    }

    [On<Events.Parted>]
    void OnTriggerExit(Collider other) => left += 1;
}
