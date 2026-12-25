using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The Animator scene's fighter whose hand is a Convex MeshCollider (Assets/Editor/AnimatorSetup.cs), which the match
    // moves with the hand's bone. Each tick, after the animator's step,
    // a ray looks down onto where the hand is along x, and another 0.3 m beside it; what they meet is kept in fields,
    // for plain C# to read.
    public class Hooker : SimulatedIdentity
    {
        public int met; // How many ticks the ray over the hand met something
        public float top; // How high it met it, the last tick
        public float time; // The base layer's normalized time, that tick
        public int beside; // How many ticks the ray beside the hand met something

        PurrAnimator anim;

        void Awake() => anim = GetComponent<PurrAnimator>();

        [Simulate]
        void Probe()
        {
            time = anim.GetCurrentAnimatorStateInfo(0).normalizedTime;
            var over = transform.position + transform.right * 0.5f + Vector3.up * 3f;
            if (Physics.Raycast(over, Vector3.down, out RaycastHit hit, 3f))
            {
                met += 1;
                top = hit.point.y;
            }
            if (Physics.Raycast(over + transform.right * 0.3f, Vector3.down, 3f)) beside += 1;
        }
    }
}
