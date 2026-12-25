using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Turns its wheel through the package's PurrHingeJoint, as code does through Unity's
    // HingeJoint: the Bodies scene's Wheel has a PurrHingeJoint about z with no motor (Assets/Editor/BodiesSetup.cs),
    // and at its first tick this turns one on, 180 degrees a second. Each tick after it reads the hinge's speed and
    // whether its motor is on, kept for plain C# to read.
    public class Turner : SimulatedIdentity
    {
        public float speed;
        public bool motored;
        public int ticks;

        [Simulate]
        void Turn()
        {
            var hinge = GetComponent<PurrHingeJoint>();
            if (hinge == null)
                return;
            ticks += 1;
            if (!hinge.useMotor)
            {
                hinge.motor = new JointMotor { targetVelocity = 180, force = 100 };
                hinge.useMotor = true;
            }
            motored = hinge.useMotor;
            speed = hinge.velocity;
        }
    }
}
