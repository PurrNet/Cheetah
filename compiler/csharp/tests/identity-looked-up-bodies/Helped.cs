// A body or a wheel handed to a method that changes it, which changes it before the step as the caller's own line would:
// the caller's own, one looked up, one kept in a field, and through a method that only hands it on.

using PurrNet.Cheetah;
using UnityEngine;

public class Helped : SimulatedIdentity
{
    public PurrRigidbody body;
    public PurrWheelCollider wheel;
    public float speed;
    PurrRigidbody rb;

    void Awake() => rb = GetComponent<PurrRigidbody>();

    [Simulate]
    void Own() => Push(rb);

    [Simulate]
    void Field() => Push(body);

    [Simulate]
    void Looked()
    {
        speed = 0;
        if (TryGetComponent(out PurrRigidbody mine)) // expect: PCS0901
            Push(mine);
    }

    [Simulate]
    void Turned() => Turn(wheel);

    [Simulate]
    void Twice() => HandOn(body);

    // Changes nothing, and so waits for nothing
    [Simulate]
    void Asked() => speed = SpeedOf(body);

    void HandOn(PurrRigidbody of) => Push(of);
    static void Push(PurrRigidbody of) => of.AddForce(Vector3.up); // expect: PCS0938
    static void Turn(PurrWheelCollider of) => of.motorTorque = 3; // expect: PCS0938
    static float SpeedOf(PurrRigidbody of) => of.linearVelocity.magnitude; // expect: PCS0938
}
