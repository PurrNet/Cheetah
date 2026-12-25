// A box hinged about x whose drive and targets are given what would take a joint away: NaN, infinities, numbers past
// the largest float's root and less than none. The joint stays, every number it gives Box3D is one it takes, and each
// is read back as the simulation holds it: a NaN the number it had (Unity's default at first, what tick 10 set at tick
// 25), a drive's spring, damper and force none below 0 and the largest float for an infinity, a target's part a million
// at the most either way, a turn that isn't one the turn it had and one of huge parts its unit turn.

using PurrNet.Cheetah;
using UnityEngine;

public class Wild : SimulatedIdentity
{
    public float zero, spring, damper, most, spinX, spinY, spinZ, placeX, turnX, turnW;
    public int ticks;
    PurrConfigurableJoint joint;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        float nan = zero / zero, infinite = 1 / zero;
        if (joint == null)
        {
            joint = GetComponent<PurrConfigurableJoint>();
            if (joint == null)
                return;
            joint.angularXDrive = new JointDrive { positionSpring = nan, positionDamper = infinite, maximumForce = -1 };
            joint.targetRotation = new Quaternion(nan, 0, 0, 1);
            joint.targetAngularVelocity = new Vector3(infinite, nan, 1e30f);
            joint.targetPosition = new Vector3(-infinite, 2e6f, nan);
            joint.rotationDriveMode = (RotationDriveMode)7;
            return;
        }
        spring = joint.angularXDrive.positionSpring;
        damper = joint.angularXDrive.positionDamper;
        most = joint.angularXDrive.maximumForce;
        spinX = joint.targetAngularVelocity.x;
        spinY = joint.targetAngularVelocity.y;
        spinZ = joint.targetAngularVelocity.z;
        placeX = joint.targetPosition.x;
        turnX = joint.targetRotation.x;
        turnW = joint.targetRotation.w;
        if (ticks == 10)
        {
            joint.angularXDrive = new JointDrive { positionSpring = 3.0e38f, positionDamper = 3.0e38f, maximumForce = infinite };
            joint.targetRotation = new Quaternion(1e30f, 1e30f, 0, 0);
            joint.targetAngularVelocity = new Vector3(1e7f, -1e7f, 0);
        }
        if (ticks == 25)
        {
            joint.angularXDrive = new JointDrive { positionSpring = nan, positionDamper = nan, maximumForce = nan };
            joint.targetRotation = new Quaternion(nan, nan, nan, nan);
            joint.targetAngularVelocity = new Vector3(nan, nan, nan);
        }
    }
}
