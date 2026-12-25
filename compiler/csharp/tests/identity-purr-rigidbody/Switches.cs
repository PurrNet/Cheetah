// What a body is, read and set: kinematic, pulled by gravity, asleep, its drag, and continuous collision. A body
// made kinematic stops, as Unity's does, and takes no push; one that is kinematic goes at the speed the code gives
// it; one made dynamic again falls once gravity pulls it.

using PurrNet.Cheetah;
using UnityEngine;

public class Switches : SimulatedIdentity
{
    public int ticks;
    public bool kinematic, pulled, sleeping;
    public float drag;
    public Vector3 moving;

    [Simulate]
    void Switch()
    {
        var rb = GetComponent<PurrRigidbody>();
        ticks += 1;
        kinematic = rb.isKinematic;
        pulled = rb.useGravity;
        sleeping = rb.IsSleeping();
        drag = rb.linearDamping;
        moving = rb.linearVelocity;
        if (ticks == 1)
            rb.AddForce(Vector3.forward * 2, ForceMode.VelocityChange);
        else if (ticks == 2)
        {
            rb.isKinematic = true;
            rb.AddForce(Vector3.up, ForceMode.VelocityChange);
        }
        else if (ticks == 3)
            rb.linearVelocity = Vector3.right;
        else if (ticks == 4)
        {
            rb.isKinematic = false;
            rb.useGravity = true; // 10 a second down each second: 0.2 a tick
        }
        else if (ticks == 5)
        {
            rb.useGravity = false;
            rb.drag = 0.5f;
        }
        else if (ticks == 6)
            rb.Sleep();
        else if (ticks == 8)
            rb.WakeUp();
        GetComponent<PurrRigidbody>().collisionDetectionMode = CollisionDetectionMode.ContinuousDynamic;
    }
}
