// The object's own body and wheel, looked up by a test that isn't at the method's top: the rest of the method runs for an
// object that has none too, so its system goes over every one of the class and asks the World for the body where the
// test is. What is changed is changed in an Edit, before the step.

using PurrNet.Cheetah;
using UnityEngine;

public class Loose : SimulatedIdentity
{
    public int ticks;
    public float speed;
    public Vector3 at;
    public PurrRigidbody kept;

    [Simulate]
    void Pushed()
    {
        ticks++;
        if (TryGetComponent(out PurrRigidbody rb)) // expect: PCS0901
            rb.AddForce(Vector3.up * rb.mass);
    }

    [Simulate]
    void Weighed()
    {
        ticks++;
        var rb = GetComponent<PurrRigidbody>(); // expect: PCS0901
        if (rb != null)
        {
            rb.mass = 2;
            rb.linearVelocity += Vector3.up;
            at = rb.position;
        }
    }

    [Simulate]
    void Driven()
    {
        ticks++;
        if (TryGetComponent(out PurrWheelCollider wheel)) // expect: PCS0901
        {
            wheel.motorTorque = 100;
            speed = wheel.isGrounded ? wheel.rpm : 0;
        }
    }

    // Only read: before or after the step is the package's to say
    [Simulate]
    void Read()
    {
        ticks++;
        if (TryGetComponent<PurrRigidbody>(out var rb)) // expect: PCS0901
            speed = rb.linearVelocity.magnitude;
    }

    [Simulate]
    void Kept()
    {
        ticks++;
        if (TryGetComponent(out PurrRigidbody rb)) // expect: PCS0901
            kept = rb;
    }
}
