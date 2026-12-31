// A script on the body itself, that sets its own limit and then the default: it keeps its own
using PurrNet.Cheetah;
using UnityEngine;

public class Spinner : SimulatedIdentity
{
    public int ticks;
    public float may;

    [Simulate]
    void Run()
    {
        var rb = GetComponent<PurrRigidbody>();
        ticks++;
        rb.angularVelocity = new Vector3(0, 400, 0);
        if (ticks == 2)
        {
            rb.maxAngularVelocity = 4;
            Physics.defaultMaxAngularSpeed *= 1;
        }
        may = rb.maxAngularVelocity;
    }
}
