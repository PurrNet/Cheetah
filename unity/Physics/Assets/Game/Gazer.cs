using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The Animator scene's humanoid (Assets/Editor/AnimatorSetup.cs), which the match's animator, PurrAnimator, plays at
    // its rest: while `looking`, a [View] has its head look at `target`, this machine's own look,
    // which the screen shows the frame it's set and the match never has. Both fields are
    // this machine's ([Local]), which a test writes.
    public class Gazer : SimulatedIdentity
    {
        [Local] public bool looking;
        [Local] public Vector3 target;

        PurrAnimator anim;

        void Awake() => anim = GetComponent<PurrAnimator>();

        [View]
        void Gaze()
        {
            if (!looking) return;
            anim.SetLookAtPosition(target);
            anim.SetLookAtWeight(1);
        }
    }
}
