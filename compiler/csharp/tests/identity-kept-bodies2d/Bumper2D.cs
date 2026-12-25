// What touched, as Unity's Collision2D has its body: `collision.gameObject.GetComponent<PurrRigidbody2D>()` is the other body's entity, and none where
// the other is scenery; a contact's `rigidbody` is the same. The ball starts in the block beside it and in the scenery
// under it, so its first step finds both: the block is given a linear damping of a quarter through it; the scenery is
// counted.

using PurrNet.Cheetah;
using UnityEngine;

public class Bumper2D : SimulatedIdentity
{
    public int bodies, scenery, contactBodies;
    public float damped;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        if (collision.contactCount > 0 && collision.GetContact(0).collider.GetComponentInParent<PurrRigidbody2D>() != null)
            contactBodies += 1;
        var body = collision.gameObject.GetComponent<PurrRigidbody2D>();
        if (body == null)
        {
            scenery += 1;
            return;
        }
        bodies += 1;
        body.linearDamping = 0.25f;
        damped = body.linearDamping;
    }
}
