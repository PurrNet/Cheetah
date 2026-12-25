// What a handler of Touched under a name of its own reads of the other: the other's object
// and its components (`other`, what a Collision's `gameObject` and a trigger Collider's object are), its collider
// (`collider`, kept as its object), whether the other is a body (its `attachedRigidbody`), and whether one of the two
// is a trigger. Spikes hurt what touches them, once a touch.

using PurrNet.Cheetah;
using UnityEngine;

public class Spikes : SimulatedIdentity
{
    public int damage = 1;
    public GameObject lastCollider;
    public int bodies;

    [On<Events.Touched>]
    void Hurt(Events.Touched touched)
    {
        if (touched.trigger)
            return;
        lastCollider = touched.collider.gameObject;
        if (touched.collider.GetComponentInParent<PurrRigidbody>() != null)
            bodies += 1;
        if (touched.other.TryGetComponent<Health>(out var health))
            health.hp -= damage;
    }
}
