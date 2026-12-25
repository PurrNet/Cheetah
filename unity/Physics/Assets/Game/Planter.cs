using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The Animator scene's leg (Assets/Editor/AnimatorSetup.cs), which the match's animator, PurrAnimator, plays at its
    // rest: while `planting`, a [View] plants its foot at `goal`, this machine's own IK,
    // which the screen shows the frame it's set and the match never has. Both fields are this machine's ([Local]), which
    // a test writes.
    public class Planter : SimulatedIdentity
    {
        [Local] public bool planting;
        [Local] public Vector3 goal;

        PurrAnimator anim;

        void Awake() => anim = GetComponent<PurrAnimator>();

        [View]
        void Plant()
        {
            if (!planting) return;
            anim.SetIKPosition("Hips/Thigh/Shin/Foot", goal);
            anim.SetIKPositionWeight("Hips/Thigh/Shin/Foot", 1);
        }
    }
}
