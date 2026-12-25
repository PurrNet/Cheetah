// A body with two colliders on the floor, its own box and a part's: a Stay a pair of colliders, two a tick, whose
// `otherCollider`s (Unity 2D's word for this object's own) are the two.

using PurrNet.Cheetah;
using UnityEngine;

public class Pair : SimulatedIdentity
{
    public int stays, own;

    [On<Events.Touched2D>]
    void OnCollisionStay2D(Collision2D collision)
    {
        stays += 1;
        if (collision.otherCollider == gameObject)
            own += 1;
    }
}
