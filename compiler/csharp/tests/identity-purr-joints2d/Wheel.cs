// A disc on a hinge to the world at its middle: its code turns the motor on, at 90 degrees a second by up to 1000
// newton meters. The hinge's angle is the world's from the disc's, so the disc turns at -90 and the joint's speed
// reads 90.
using PurrNet.Cheetah;
using UnityEngine;

public class Wheel : SimulatedIdentity
{
    public int ticks;
    public float angle, speed, motorSpeed;
    public bool motorOn;

    [Simulate]
    void FixedUpdate()
    {
        var hinge = GetComponent<PurrHingeJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            hinge.useMotor = true;
            hinge.motor = new JointMotor2D { motorSpeed = 90, maxMotorTorque = 1000 };
        }
        angle = hinge.jointAngle;
        speed = hinge.jointSpeed;
        motorSpeed = hinge.motor.motorSpeed;
        motorOn = hinge.useMotor;
    }
}
