using PurrNet.Cheetah;
using UnityEngine;

// A read of another entity's body beside a change of one keeps the method on one thread (PCS0902): its fix reads the
// body as the tick started, as a simulated script's is. A Transform held as itself has no start of the tick to read.
public class Hauls : SimulatedIdentity
{
    public PurrRigidbody load;
    public PurrRigidbody2D sled;
    public float weight;
    public Vector2 sliding;

    [Simulate]
    void Haul()
    {
        if (load == null || sled == null) return;
        weight = load.Previous().mass;
        load.AddForce(Vector3.up * weight);
        sliding = sled.Previous().linearVelocity;
        sled.AddForce(Vector2.right);
    }
}
