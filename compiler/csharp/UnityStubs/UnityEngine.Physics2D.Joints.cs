// Stand-ins for the values Unity's 2D joints take and give, beside UnityEngine.Physics2D.cs, written by hand from
// Unity's documented names (6000.x): what the package's own 2D joints (PurrHingeJoint2D and the others,
// unity/dev.purrnet.cheetah/Runtime/Api) name in their members, so they compile here as they do in Unity. The
// simulation's code reaches no 2D joint yet, so nothing is lowered of these. Unity's own 2D joints are here by a few
// of their members, for the code that names one to compile and be refused (Lowerer.Unity.Physics.Own.cs).

namespace UnityEngine
{
    public partial class Joint2D : Behaviour
    {
        public Rigidbody2D connectedBody { get => default; set { } }
        public bool enableCollision { get => default; set { } }
        public float breakForce { get => default; set { } }
    }

    public partial class AnchoredJoint2D : Joint2D
    {
        public Vector2 anchor { get => default; set { } }
        public Vector2 connectedAnchor { get => default; set { } }
    }

    public partial class HingeJoint2D : AnchoredJoint2D
    {
        public bool useMotor { get => default; set { } }
        public JointMotor2D motor { get => default; set { } }
    }

    public partial class TargetJoint2D : Joint2D
    {
        public Vector2 target { get => default; set { } }
    }

    public partial struct JointMotor2D
    {
        public float motorSpeed { get => default; set { } }
        public float maxMotorTorque { get => default; set { } }
    }

    public partial struct JointAngleLimits2D
    {
        public float min { get => default; set { } }
        public float max { get => default; set { } }
    }

    public partial struct JointTranslationLimits2D
    {
        public float min { get => default; set { } }
        public float max { get => default; set { } }
    }

    public partial struct JointSuspension2D
    {
        public float dampingRatio { get => default; set { } }
        public float frequency { get => default; set { } }
        public float angle { get => default; set { } }
    }

    public enum JointBreakAction2D
    {
        Ignore = 0,
        CallbackOnly = 1,
        Disable = 2,
        Destroy = 3,
    }

    public enum JointLimitState2D
    {
        Inactive = 0,
        LowerLimit = 1,
        UpperLimit = 2,
        EqualLimits = 3,
    }
}
