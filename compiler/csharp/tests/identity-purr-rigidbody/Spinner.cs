// A body's turn and the pushes along its own axes: turned a quarter about y, its z is the world's x. A torque's
// impulse turns it by the body's inertia, the 2 kilogram cube's 2 * (1 + 1) / 12 = 1/3 about every axis.

using PurrNet.Cheetah;
using UnityEngine;

public class Spinner : SimulatedIdentity
{
    public int ticks;
    public Vector3 spin, moving;

    [Simulate]
    void Turn()
    {
        var rb = GetComponent<PurrRigidbody>();
        ticks += 1;
        spin = rb.angularVelocity;
        moving = rb.linearVelocity;
        if (ticks == 1)
            rb.rotation = Quaternion.Euler(0, 90, 0);
        else if (ticks == 2)
            rb.AddRelativeForce(0, 0, 4, ForceMode.VelocityChange); // 4 along its z: the world's x
        else if (ticks == 3)
            rb.AddRelativeTorque(0, 0, 3, ForceMode.VelocityChange); // 3 about its z: the world's x
        else if (ticks == 4)
        {
            rb.angularVelocity = Vector3.zero;
            rb.AddTorque(Vector3.up * 2, ForceMode.Impulse); // 2 over 1/3: 6 about y
        }
        else if (ticks == 5)
            rb.AddTorque(0, 50, 0); // a torque over the tick: 50 * 0.02 * 3, 3 more about y
    }
}
