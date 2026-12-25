// What touched, as Unity's Collision has its body: `collision.gameObject.GetComponent<PurrRigidbody>()` is the other body's entity, and none where the
// other is scenery. The ball starts in the block beside it and in the scenery under it, so its first step finds both:
// the block, of 3 kilograms, is given a linear damping of a quarter through it; the scenery is counted.

using PurrNet.Cheetah;
using UnityEngine;

public class Bumper : SimulatedIdentity
{
    public int bodies, scenery;
    public float bumped;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        var body = collision.gameObject.GetComponent<PurrRigidbody>();
        if (body == null)
        {
            scenery += 1;
            return;
        }
        bodies += 1;
        bumped = body.mass;
        body.linearDamping = 0.25f;
    }
}
