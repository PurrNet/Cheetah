// A 2D trigger on a child of a Rigidbody2D's object, a sword's edge: what passes through it and has Health takes 10.

using PurrNet.Cheetah;
using UnityEngine;

public class Hitbox : SimulatedIdentity
{
    public int entered, left;

    [On<Events.Touched2D>]
    void OnTriggerEnter2D(Collider2D other)
    {
        entered += 1;
        var health = other.GetComponent<Health>();
        if (health != null)
            health.TakeDamage(10);
    }

    [On<Events.Parted2D>]
    void OnTriggerExit2D(Collider2D other) => left += 1;
}
