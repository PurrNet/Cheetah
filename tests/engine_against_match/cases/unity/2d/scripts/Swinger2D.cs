using PurrNet.Cheetah;
using UnityEngine;

// A hinge of its own whose motor turns round at its ends
public class Swinger2D : SimulatedIdentity
{
    public float angle, way = 90;
    PurrHingeJoint2D hinge;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() { hinge = GetComponent<PurrHingeJoint2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        angle = hinge.jointAngle;
        if (angle > 50) way = -90;
        if (angle < -50) way = 90;
        JointMotor2D motor = hinge.motor;
        motor.motorSpeed = way;
        motor.maxMotorTorque = 100;
        hinge.motor = motor;
        hinge.useMotor = true;
    }
}
