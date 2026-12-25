// A box hinged about x, its Angular X Drive 20 newton meters a radian with a damper of 3 toward a target turn of 30
// degrees about x. At tick 60 the target is a turn of -20. Each tick reads the drive, its target and the drive mode back.

using PurrNet.Cheetah;
using UnityEngine;

public class Turner : SimulatedIdentity
{
    public float spring, damper, most, targetX;
    public int ticks, mode;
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
            joint.angularXDrive = new JointDrive { positionSpring = 20, positionDamper = 3, maximumForce = 1000 };
            joint.targetRotation = Quaternion.Euler(30, 0, 0);
            return;
        }
        spring = joint.angularXDrive.positionSpring;
        damper = joint.angularXDrive.positionDamper;
        most = joint.angularXDrive.maximumForce;
        targetX = joint.targetRotation.x;
        mode = (int)joint.rotationDriveMode;
        if (ticks == 60)
            joint.targetRotation = Quaternion.Euler(-20, 0, 0);
    }
}
