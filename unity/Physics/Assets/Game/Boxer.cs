using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A fighter of the Animator scene (Assets/Editor/AnimatorSetup.cs), played by the match's animator, PurrAnimator:
    // commands set its Speed and its Punch trigger before the animator's step, and after
    // it the class reads what this tick played, its state and the root's motion, and looks down beside it for its hand,
    // a BoxCollider on the hand's bone that the match moves with the pose. The Jab clip's event, whose Function is
    // HitboxOn, is heard as the game's own event. What it sees is kept in fields, for plain C# to read.
    public class Boxer : SimulatedIdentity
    {
        public float speed;
        public bool punch;
        public int punches;
        public bool jabbing;
        public int jabs; // How many ticks the base layer's state was Jab
        public float jabTime; // Jab's normalized time, the last tick it played
        public int heard;
        public int triggerTick, eventTick;
        public float radius;
        public string bone;
        public float heardAt; // Jab's normalized time as its event was heard
        public int struck; // How many ticks the ray beside it met something
        public Vector3 struckAt; // Where it first did
        public Vector3 moved; // The root's motion this tick, in the world

        PurrAnimator anim;

        void Awake() => anim = GetComponent<PurrAnimator>();

        [Command]
        public void Walk(float to, [Sender] PlayerID sender = default)
        {
            speed = to;
        }

        [Command]
        public void Punch([Sender] PlayerID sender = default)
        {
            punch = true;
        }

        // Sets: before the animator's step, so this tick plays what it sets
        [Simulate]
        void Drive()
        {
            anim.SetFloat("Speed", speed);
            if (punch)
            {
                anim.SetTrigger("Punch");
                triggerTick = Match.tick;
                punch = false;
                punches += 1;
            }
        }

        // Reads: after the step, what this tick played
        [Simulate]
        void Watch()
        {
            var state = anim.GetCurrentAnimatorStateInfo(0);
            jabbing = state.IsName("Jab");
            if (jabbing)
            {
                jabs += 1;
                jabTime = state.normalizedTime;
            }
            moved = anim.deltaPosition;
            // A ray down 0.9 m out along its x from its middle, from 1.5 m up to half a meter: the hand's box meets it
            // only when the Jab has it out
            var from = transform.position + transform.right * 0.9f + Vector3.up * 1.5f;
            if (Physics.Raycast(from, Vector3.down, out RaycastHit hit, 1f))
            {
                if (struck == 0) struckAt = hit.point;
                struck += 1;
            }
        }

        // The Jab clip's event, its Function "HitboxOn": its Float and String are the struct's fields
        [On<HitboxOn>]
        void Open(HitboxOn e)
        {
            eventTick = Match.tick;
            heard += 1;
            radius = e.radius;
            bone = e.bone;
            heardAt = jabTime;
        }
    }

    // What a clip's event whose Function is HitboxOn sends: its String the bone, its Float the radius
    public struct HitboxOn : IEvent
    {
        public string bone;
        public float radius;
    }
}
