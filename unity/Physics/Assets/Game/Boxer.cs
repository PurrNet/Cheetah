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
        public Arm arm; // Its hand's bone, set in the Inspector: read as any Transform is
        public Vector3 handAt, handAngles, handInWorld; // Where it's read to be, on its parent and in the world
        public int felt; // How many ticks of Move the hand was where Move's time has it,
        public float astray; // ...and how far off it ever was

        public float raise; // How far over the animation's place Lift puts the hand, each tick anew
        public int raised, metRaised; // How many ticks it did, and in how many the hand's box was there
        public Vector3 raisedTo;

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

        [Command]
        public void Raise(float by, [Sender] PlayerID sender = default)
        {
            raise = by;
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

        // Reads the bone's own Transform and says nothing of the animator: after the step too, as that's what moves it
        [Simulate]
        void Feel()
        {
            if (arm.hand == null) return;
            handAt = arm.hand.localPosition;
            handAngles = arm.hand.localEulerAngles;
            handInWorld = arm.hand.position;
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
            // Idle's hand is as high as its loop's time, in seconds; the last sample of a loop is on its way back down
            var looped = state.normalizedTime - Mathf.Floor(state.normalizedTime);
            if (arm.hand != null && speed == 0 && !jabbing && !anim.IsInTransition(0) && looped > 0.02f && looped < 0.98f)
            {
                felt += 1;
                astray = Mathf.Max(astray, Mathf.Abs(handAt.y - looped));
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

        // Moves the bone, after the animation has placed it: its box and what the screen shows go there with it
        [Simulate, After(Stages.Animation), After(nameof(Watch))]
        void Lift()
        {
            if (raise == 0 || arm.hand == null) return;
            arm.hand.localPosition += Vector3.up * raise;
            raisedTo = arm.hand.position;
            raised += 1;
        }

        [Simulate, After(Stages.Physics)]
        void Meet()
        {
            if (raise != 0 && arm.hand != null && Physics.OverlapSphere(raisedTo, 0.01f).Length > 0) metRaised += 1;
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

    // What a rig's script holds of a limb
    [System.Serializable]
    public struct Arm
    {
        public Transform hand;
    }

    // What a clip's event whose Function is HitboxOn sends: its String the bone, its Float the radius
    public struct HitboxOn : IEvent
    {
        public string bone;
        public float radius;
    }
}
