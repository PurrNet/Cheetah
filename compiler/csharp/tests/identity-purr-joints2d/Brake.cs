// A friction joint's forces, read and set
using PurrNet.Cheetah;
using UnityEngine;

public class Brake : SimulatedIdentity
{
    public int ticks;
    public float force, torque;

    [Simulate]
    void FixedUpdate()
    {
        var friction = GetComponent<PurrFrictionJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            friction.maxForce = 20;
            friction.maxTorque = 5;
        }
        force = friction.maxForce;
        torque = friction.maxTorque;
    }
}
