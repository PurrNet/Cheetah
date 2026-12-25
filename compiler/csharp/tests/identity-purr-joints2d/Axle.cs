// A wheel joint's suspension and motor, read and set
using PurrNet.Cheetah;
using UnityEngine;

public class Axle : SimulatedIdentity
{
    public int ticks;
    public float frequency, angle, speed;

    [Simulate]
    void FixedUpdate()
    {
        var wheel = GetComponent<PurrWheelJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            var suspension = wheel.suspension;
            suspension.frequency = 3;
            wheel.suspension = suspension;
            wheel.motor = new JointMotor2D { motorSpeed = -180, maxMotorTorque = 100 };
            wheel.useMotor = true;
        }
        frequency = wheel.suspension.frequency;
        angle = wheel.jointAngle;
        speed = wheel.jointSpeed;
    }
}
