using PurrNet.Cheetah;
using UnityEngine;

// A package's component: a body, which moves the object from the tick's end
public class Thrower : SimulatedIdentity
{
    public int ticks;
    public float mass, speed;

    [Simulate]
    void Throws()
    {
        if (ticks++ > 0) return;
        var body = gameObject.AddComponent<PurrRigidbody>();
        body.useGravity = false;
        body.mass = 3;
        body.linearVelocity = Vector3.up * 5;
        mass = GetComponent<PurrRigidbody>().mass;
        speed = body.linearVelocity.y;
    }
}
