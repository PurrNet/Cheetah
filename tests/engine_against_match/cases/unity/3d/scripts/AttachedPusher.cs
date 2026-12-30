using PurrNet.Cheetah;
using UnityEngine;

// The same by the collider's attachedRigidbody, which finds the body above a compound's part
public class AttachedPusher : SimulatedIdentity
{
    public Vector3 kick = new Vector3(0, 6, 0);
    public int met;

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        if (other.attachedRigidbody == null) return;
        met++;
        other.attachedRigidbody.AddForce(kick, ForceMode.VelocityChange);
    }
}
