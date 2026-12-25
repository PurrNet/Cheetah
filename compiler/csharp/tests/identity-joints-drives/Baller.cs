// A box on a ball joint at its middle in Slerp mode, its Slerp Drive 20 newton meters a radian with a damper of 3 toward a
// target turn of 30 degrees about y.

using PurrNet.Cheetah;
using UnityEngine;

public class Baller : SimulatedIdentity
{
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
            joint.rotationDriveMode = RotationDriveMode.Slerp;
            joint.slerpDrive = new JointDrive { positionSpring = 20, positionDamper = 3, maximumForce = float.MaxValue };
            joint.targetRotation = Quaternion.Euler(0, 30, 0);
            return;
        }
        mode = (int)joint.rotationDriveMode;
    }
}
