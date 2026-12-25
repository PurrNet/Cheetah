// A body with two colliders on the floor, its own box and a part's: a Stay a pair of colliders, two a tick, whose
// `thisCollider`s are the two.

using PurrNet.Cheetah;
using UnityEngine;

public class Pair : SimulatedIdentity
{
    public int stays, own;

    [On<Events.Touched>]
    void OnCollisionStay(Collision collision)
    {
        stays += 1;
        if (collision.thisCollider == gameObject)
            own += 1;
    }
}
