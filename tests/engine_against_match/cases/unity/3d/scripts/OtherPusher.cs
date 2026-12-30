using PurrNet.Cheetah;
using UnityEngine;

// Pushes the bodies in its trigger, as a fan or a jump pad does
public class OtherPusher : SimulatedIdentity
{
    public Vector3 push = new Vector3(0, 15, 0), kick;
    public int met;

    [On<Events.Touched>]
    void OnTriggerStay(Collider other)
    {
        PurrRigidbody rb = other.GetComponent<PurrRigidbody>();
        if (rb != null) rb.AddForce(push);
    }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        PurrRigidbody rb = other.GetComponent<PurrRigidbody>();
        if (rb == null) return;
        met++;
        rb.AddForce(kick, ForceMode.VelocityChange);
    }
}
