// Its mass and where its weight is centered, read and set. Made 4 kilograms, a push of 2 at once is half a meter a
// second, where the 2 kilograms it has would make it one; doubled, it is 8; a mass of nothing is kept as Unity keeps
// it, 1e-7. Its weight centered a meter along its x, it turns about that point, so its own place goes round it: set
// turning a radian a second about z, in a tick of 0.02 seconds its place goes from (30, 0, 0) to the center (31, 0, 0)
// less (cos 0.02, sin 0.02, 0). Centered where its box puts it again, its center is automatic.

using PurrNet.Cheetah;
using UnityEngine;

public class Weigher : SimulatedIdentity
{
    public int ticks;
    public float mass;
    public bool automatic;
    public Vector3 moving, at;

    [Simulate]
    void Weigh()
    {
        var rb = GetComponent<PurrRigidbody>();
        ticks += 1;
        mass = rb.mass;
        automatic = rb.automaticCenterOfMass;
        moving = rb.linearVelocity;
        at = rb.position;
        if (ticks == 1)
        {
            rb.mass = 4;
            rb.AddForce(Vector3.right * 2, ForceMode.Impulse);
        }
        else if (ticks == 2)
        {
            rb.mass *= 2;
            rb.linearVelocity = Vector3.zero;
        }
        else if (ticks == 3)
            rb.mass = 0;
        else if (ticks == 4)
        {
            rb.mass = 2;
            rb.centerOfMass = Vector3.right;
        }
        else if (ticks == 5)
            rb.angularVelocity = new Vector3(0, 0, 1);
        else if (ticks == 6)
            rb.angularVelocity = Vector3.zero;
        else if (ticks == 7)
            rb.ResetCenterOfMass();
    }
}
