using PurrNet.Cheetah;
using UnityEngine;

// A joint, set in the lines right after its AddComponent, or found by another line and set later on: the same joint
public class Hinged : SimulatedIdentity
{
    public bool later;
    public int ticks, found;
    public float limit, speed;
    PurrHingeJoint hinge;

    [Simulate]
    void Hinges()
    {
        if (ticks++ > 0) return;
        if (!later)
        {
            hinge = gameObject.AddComponent<PurrHingeJoint>();
            hinge.axis = Vector3.up;
            hinge.anchor = new Vector3(-0.5f, 0, 0);
            hinge.useLimits = true;
            hinge.limits = new JointLimits { min = -30, max = 60 };
            hinge.useMotor = true;
            hinge.motor = new JointMotor { targetVelocity = 90, force = 50 };
            hinge.breakForce = 5000;
            return;
        }
        hinge = gameObject.AddComponent<PurrHingeJoint>();
        found = GetComponent<PurrHingeJoint>() == hinge ? 1 : 2;
        hinge.axis = Vector3.up;
        hinge.anchor = new Vector3(-0.5f, 0, 0);
        found += 10;
        var same = GetComponent<PurrHingeJoint>();
        same.useLimits = true;
        same.limits = new JointLimits { min = -30, max = 60 };
        same.useMotor = true;
        same.motor = new JointMotor { targetVelocity = 90, force = 50 };
        same.breakForce = 5000;
        if (hinge == null) return;
        limit = hinge.limits.max;
        speed = hinge.motor.targetVelocity;
    }
}
