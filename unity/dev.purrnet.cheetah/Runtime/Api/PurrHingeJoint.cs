// Unity's HingeJoint for an object whose body is a PurrRigidbody: its fields, saved as Unity saves them, and its
// members (PurrJoint.cs).

#if PURR_UNITY_PHYSICS
using System.ComponentModel;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Lets a body turn around one axis, like a door.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Hinge Joint")]
    public sealed class PurrHingeJoint : PurrJoint
    {
        private protected override string Settings => "Box3D.RevoluteJoint";
        [SerializeField] bool m_UseSpring;
        [SerializeField] Spring m_Spring;
        [SerializeField] bool m_UseMotor;
        [SerializeField] Motor m_Motor;
        [SerializeField] bool m_UseLimits;
        [SerializeField] bool m_ExtendedLimits;
        [SerializeField] bool m_UseAcceleration;
        [SerializeField] Limits m_Limits = new Limits { bounceMinVelocity = 0.2f };

        /// <summary>Whether the spring turns it.</summary>
        public bool useSpring { get => m_UseSpring; set => Set(ref m_UseSpring, value, "useSpring"); }

        /// <summary>The spring that turns it to an angle, in degrees.</summary>
        public JointSpring spring { get => Of(m_Spring); set => Set(ref m_Spring, Of(value), "spring"); }

        /// <summary>Whether the motor turns it.</summary>
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }

        /// <summary>
        /// The motor that turns it: the speed to reach, in degrees per second, and the most force to do it with.
        /// </summary>
        public JointMotor motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }

        /// <summary>Whether it only turns between its limits.</summary>
        public bool useLimits { get => m_UseLimits; set => Set(ref m_UseLimits, value, "useLimits"); }

        /// <summary>The least and the most it can turn, in degrees. No more than 178 either way.</summary>
        public JointLimits limits { get => Of(m_Limits); set => Set(ref m_Limits, Of(value), "limits"); }

        /// <summary>Whether the spring turns a heavy body as fast as a light one.</summary>
        public bool useAcceleration { get => m_UseAcceleration; set => Set(ref m_UseAcceleration, value, "useAcceleration"); }

        // How far the hinge is turned and how fast it turns, as the match has it (zero where it hasn't the joint), in
        // degrees, worked out as simulated code's (UnityHingeAngle, UnityHingeVelocity): the object's frame of the joint
        // (`B`, its body turned by its rotation) from the connected one's (`A`), about the joint's axis, the frame's z
        /// <summary>How far it's turned from where it started, in degrees.</summary>
        public float angle => Held(out var j) ? AngleOf(j) : 0f;

        /// <summary>How fast it turns, in degrees per second.</summary>
        public float velocity => Held(out var j) ? VelocityOf(j) : 0f;

        // turnA = rotA * rotationA, turnB = rotB * rotationB; r = inverse(turnA) * turnB, of the shorter way round;
        // 2 atan2(r.z, r.w). Worked out by hand, in doubles, as the package's other reads are (PurrJoint2D)
        static float AngleOf(in IdentityJoint3D j)
        {
            Multiply(j.A.Rotation, j.RotationA, out var ax, out var ay, out var az, out var aw);
            Multiply(j.B.Rotation, j.RotationB, out var bx, out var by, out var bz, out var bw);
            // The inverse of a unit quaternion is its conjugate: (-ax, -ay, -az, aw) * (bx, by, bz, bw)
            var rz = aw * bz - ax * by + ay * bx - az * bw;
            var rw = aw * bw + ax * bx + ay * by + az * bz;
            if (rw < 0)
            {
                rz = -rz;
                rw = -rw;
            }
            return (float)(2 * System.Math.Atan2(rz, rw) * (180 / System.Math.PI)); // (The package's Math is the simulation's)
        }

        // The two bodies' spin about the joint's axis, the object's frame's z (rotB * rotationB turning (0, 0, 1)), in
        // degrees a second
        static float VelocityOf(in IdentityJoint3D j)
        {
            Multiply(j.B.Rotation, j.RotationB, out var x, out var y, out var z, out var w);
            // A unit quaternion's turn of (0, 0, 1)
            var axisX = 2 * (x * z + w * y);
            var axisY = 2 * (y * z - w * x);
            var axisZ = 1 - 2 * (x * x + y * y);
            var spin = j.B.AngularVelocity;
            var other = j.A.AngularVelocity;
            return (float)(((spin.x - other.x) * axisX + (spin.y - other.y) * axisY + (spin.z - other.z) * axisZ) * (180 / System.Math.PI));
        }

        static void Multiply(in Quaternion p, in Quaternion q, out double x, out double y, out double z, out double w)
        {
            x = (double)p.w * q.x + (double)p.x * q.w + (double)p.y * q.z - (double)p.z * q.y;
            y = (double)p.w * q.y - (double)p.x * q.z + (double)p.y * q.w + (double)p.z * q.x;
            z = (double)p.w * q.z + (double)p.x * q.y - (double)p.y * q.x + (double)p.z * q.w;
            w = (double)p.w * q.w - (double)p.x * q.x - (double)p.y * q.y - (double)p.z * q.z;
        }

        // PhysX's, which the simulation's hinge has nothing for (PCS0533 where it is simulated)
        [EditorBrowsable(EditorBrowsableState.Never)] public bool extendedLimits { get => m_ExtendedLimits; set => Set(ref m_ExtendedLimits, value, "extendedLimits"); }
    }
}
#endif
