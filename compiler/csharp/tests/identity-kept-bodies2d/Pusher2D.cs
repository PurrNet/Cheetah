// A Rigidbody2D another entity has, kept in a field the Inspector shows and code fills: the attachedRigidbody of what
// an overlap met, which names the entity that has the body. Its members are that body's, read through the World and
// changed in an Edit. The overlap meets two colliders, the crate and the scenery under it, and scenery has no
// Rigidbody2D: one body. The crate is 2 meters by 1 of density 2, 4 kilograms, so a push of 2 at once is half a meter a
// second along x, read the tick after.

using PurrNet.Cheetah;
using UnityEngine;

public class Pusher2D : SimulatedIdentity
{
    public int looks, met, bodies;
    public bool pushed;
    public Vector2 crate;
    public PurrRigidbody2D target;

    [Simulate]
    void Push()
    {
        if (target == null)
        {
            looks += 1;
            foreach (var near in Physics2D.OverlapCircleAll(new Vector2(12, 0), 1f))
            {
                met += 1;
                var body = near.GetComponentInParent<PurrRigidbody2D>();
                if (body != null)
                {
                    target = body;
                    bodies += 1;
                }
            }
            return;
        }
        // (read before the push, which it doesn't see: the push is the next step's)
        crate = target.velocity; // expect: PCS0902
        if (!pushed)
        {
            target.AddForce(Vector2.right * 2, ForceMode2D.Impulse);
            pushed = true;
        }
    }
}
