// A door hinged at its left edge about the up axis, made in Start and kept in a field: its motor drives it at 90
// degrees a second, by up to 10 newton meters, to its limit of 30; at tick 40 the motor is turned the other way, and
// the door goes to -30. Each tick reads the hinge's angle, its velocity and its upper limit.

using PurrNet.Cheetah;
using UnityEngine;

public class Door : SimulatedIdentity
{
    public float angle, speed, limit;
    public int ticks;
    PurrHingeJoint hinge;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        hinge = gameObject.AddComponent<PurrHingeJoint>();
        hinge.anchor = new Vector3(-0.5f, 0, 0);
        hinge.axis = Vector3.up;
        hinge.useMotor = true;
        hinge.motor = new JointMotor { targetVelocity = 90, force = 10 };
        hinge.useLimits = true;
        hinge.limits = new JointLimits { min = -30, max = 30 };
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (hinge == null)
            return;
        angle = hinge.angle;
        speed = hinge.velocity;
        limit = hinge.limits.max;
        if (ticks == 40)
        {
            var motor = hinge.motor;
            motor.targetVelocity = -90;
            hinge.motor = motor;
        }
    }
}
