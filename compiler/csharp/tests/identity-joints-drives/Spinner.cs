// A box hinged about x, its Angular X Drive a damper of 50 alone (no spring) up to 1000 newton meters, toward a target
// angular velocity of 2 radians a second about x: Box3D's motor at that speed, pushing up to 100 newton meters, what the
// damper pushes with from standing still. At tick 60 the target is -1 radian a second.

using PurrNet.Cheetah;
using UnityEngine;

public class Spinner : SimulatedIdentity
{
    public float spin;
    public int ticks;
    PurrConfigurableJoint joint;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (joint == null)
        {
            joint = GetComponent<PurrConfigurableJoint>();
            if (joint == null)
                return;
            joint.angularXDrive = new JointDrive { positionDamper = 50, maximumForce = 1000 };
            joint.targetAngularVelocity = new Vector3(2, 0, 0);
            return;
        }
        spin = joint.targetAngularVelocity.x;
        if (ticks == 60)
            joint.targetAngularVelocity = new Vector3(-1, 0, 0);
    }
}
