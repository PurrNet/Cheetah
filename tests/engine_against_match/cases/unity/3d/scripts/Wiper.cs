using PurrNet.Cheetah;
using UnityEngine;

// A hinge that goes there and back by its motor
public class Wiper : SimulatedIdentity
{
    public float angle, way = 90;
    PurrHingeJoint hinge;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() { hinge = GetComponent<PurrHingeJoint>(); }

    [Simulate]
    void FixedUpdate()
    {
        angle = hinge.angle;
        if (angle > 50) way = -90;
        if (angle < -50) way = 90;
        JointMotor motor = hinge.motor;
        motor.targetVelocity = way;
        motor.force = 30;
        hinge.motor = motor;
        hinge.useMotor = true;
    }
}
