// A box of a kilogram whose code pushes it at points of its own with AddForceAtPosition, in each mode, and reads how
// fast two points of it go: on its tenth tick 2 up at half a meter along x (Impulse), on its twentieth 1 along z at half
// a meter up (VelocityChange), on its thirtieth 50 along x there (Acceleration), on its fortieth 100 along -z at half a
// meter along x (Force). Each tick it keeps its speed, its spin and its turn as it read them, and what GetPointVelocity
// gives of the point half a meter along x from it and GetRelativePointVelocity of the one half a meter up in its own
// frame.

using PurrNet.Cheetah;
using UnityEngine;

public class Spinner : SimulatedIdentity
{
    public int ticks;
    public Vector3 speed, spin, side, top;
    public Quaternion turn;
    PurrRigidbody rb;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
    }

    [Simulate]
    void Spin()
    {
        ticks += 1;
        speed = rb.linearVelocity;
        spin = rb.angularVelocity;
        turn = rb.rotation;
        side = rb.GetPointVelocity(rb.position + Vector3.right * 0.5f);
        top = rb.GetRelativePointVelocity(Vector3.up * 0.5f);
        if (ticks == 10)
            rb.AddForceAtPosition(Vector3.up * 2, rb.position + Vector3.right * 0.5f, ForceMode.Impulse);
        if (ticks == 20)
            rb.AddForceAtPosition(Vector3.forward, rb.position + Vector3.up * 0.5f, ForceMode.VelocityChange);
        if (ticks == 30)
            rb.AddForceAtPosition(Vector3.right * 50, rb.position + Vector3.up * 0.5f, ForceMode.Acceleration);
        if (ticks == 40)
            rb.AddForceAtPosition(Vector3.back * 100, rb.position + Vector3.right * 0.5f);
    }
}
