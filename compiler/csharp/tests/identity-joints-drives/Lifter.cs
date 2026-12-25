// A box on a slider along x, its X Drive 50 newtons a meter with a damper of 10 toward half a meter along x. At tick
// 60 its target is a quarter of a meter the other way, the drive read and set as a value.

using PurrNet.Cheetah;
using UnityEngine;

public class Lifter : SimulatedIdentity
{
    public float target;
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
            joint.xDrive = new JointDrive { positionSpring = 50, positionDamper = 10, maximumForce = float.MaxValue };
            joint.targetPosition = new Vector3(0.5f, 0, 0);
            return;
        }
        target = joint.targetPosition.x;
        if (ticks == 60)
        {
            var drive = joint.xDrive;
            drive.positionSpring = 50;
            joint.xDrive = drive;
            joint.targetPosition = new Vector3(-0.25f, 0, 0);
        }
    }
}
