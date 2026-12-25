// A Rigidbody another entity has, kept in a field that code fills: the attachedRigidbody of what an overlap met, which
// names the entity that has the body. Its members are that body's, read through the World and changed in an Edit. The
// overlap meets two colliders, the crate and the scenery under it, and scenery has no Rigidbody: one body. The crate
// weighs 4 kilograms, so a push of 2 at once is half a meter a second along x, read the tick after.

using PurrNet.Cheetah;
using UnityEngine;

public class Pusher : SimulatedIdentity
{
    public int looks, met, bodies;
    public bool pushed;
    public float weight;
    public Vector3 crate;
    public PurrRigidbody target;

    [Simulate]
    void Push()
    {
        if (target == null)
        {
            looks += 1;
            foreach (var near in Physics.OverlapSphere(new Vector3(12, 0, 0), 1f))
            {
                met += 1;
                var body = near.GetComponentInParent<PurrRigidbody>();
                if (body != null)
                {
                    target = body;
                    bodies += 1;
                }
            }
            return;
        }
        // (read before the push, which it doesn't see: the push is the next step's)
        weight = target.mass; // expect: PCS0902
        crate = target.linearVelocity; // expect: PCS0902
        if (!pushed)
        {
            target.AddForce(Vector3.right * 2, ForceMode.Impulse);
            pushed = true;
        }
    }
}
