using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Drives its PurrConfigurableJoint from code: at its first tick an Angular X Drive of 50
    // newton meters a radian with a damper of 5 toward a turn of 45 degrees about the joint's x, which
    // Assets/Editor/Setup.cs makes the world's z. Each tick after it reads the drive's spring and its target back, kept
    // for plain C# to read
    public class Raiser : SimulatedIdentity
    {
        public float spring;
        public Quaternion target;
        public int ticks;
        PurrConfigurableJoint joint;

        [Simulate]
        void Raise()
        {
            ticks += 1;
            if (joint == null)
            {
                joint = GetComponent<PurrConfigurableJoint>();
                if (joint == null)
                    return;
                joint.angularXDrive = new JointDrive { positionSpring = 50, positionDamper = 5, maximumForce = float.MaxValue };
                joint.targetRotation = Quaternion.Euler(45, 0, 0);
            }
            spring = joint.angularXDrive.positionSpring;
            target = joint.targetRotation;
        }
    }
}
