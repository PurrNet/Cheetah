using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    public enum Stance { Open, Guarded, Low }

    // What one layer of a figure's animator played in a tick
    public struct Playing
    {
        public int state, next; // Each one's full path hash, and 0 for no next
        public float time, nextAt, took, blended; // Its normalized time; the next one's seconds, and how long the blend is and has gone
    }

    // What a figure of the Hitboxes scene finds of itself in a tick, once its clips have set it
    public struct Hitting
    {
        public int at;
        public Playing first, over;
        public float cover; // The second layer's weight
        public bool fist, foot, trigger;
        public float fistMet, footMet, headMet, solidMet; // How far off a ray from 5 meters along x meets it, or -1
        public float footUp; // ...and the foot one from above it
        public float power;
        public int combo;
        public bool blocking;
        public Stance stance;
        public Vector3 aim;
    }

    // A figure of the Hitboxes scene (Assets/Editor/HitboxesSetup.cs), whose clips turn its hitboxes on, change their
    // sizes and set its own fields. Its animator goes to the state it's told
    public class Hitter : SimulatedIdentity
    {
        public float power = 1;
        public int combo = 1;
        public bool blocking;
        public Stance stance;
        public Vector3 aim = new Vector3(1, 2, 3);

        public GameObject fist;
        public BoxCollider foot;
        public SphereCollider head;
        [System.NonSerialized] public Hitting[] log = new Hitting[64]; // The last ticks', each at its tick's remainder
        public int told;

        PurrAnimator anim;
        float firstTook, overTook; // How long the last blend of each layer is
        Hitting found;

        void Awake() => anim = GetComponent<PurrAnimator>();

        // A blend of 0 is a cut
        [Command]
        public void Go(string state, int layer, float blend, float cover, [Sender] PlayerID sender = default)
        {
            told += 1;
            if (layer == 0) firstTook = blend;
            else overTook = blend;
            anim.SetLayerWeight(1, cover);
            if (blend > 0) anim.CrossFadeInFixedTime(state, blend, layer, 0f);
            else anim.Play(state, layer, 0f);
        }

        [Simulate, After(Stages.Animation)]
        void Find()
        {
            found.at = Match.tick;
            found.first = Played(0, firstTook);
            found.over = Played(1, overTook);
            found.cover = anim.GetLayerWeight(1);
            found.fist = fist.activeSelf;
            found.foot = foot.enabled;
            found.trigger = head.isTrigger;
            found.power = power;
            found.combo = combo;
            found.blocking = blocking;
            found.stance = stance;
            found.aim = aim;
        }

        Playing Played(int layer, float took)
        {
            var state = anim.GetCurrentAnimatorStateInfo(layer);
            var played = new Playing { state = state.fullPathHash, time = state.normalizedTime };
            if (!anim.IsInTransition(layer)) return played;
            var next = anim.GetNextAnimatorStateInfo(layer);
            (played.next, played.nextAt, played.took, played.blended) = (next.fullPathHash, next.normalizedTime * next.length, took, anim.GetAnimatorTransitionInfo(layer).normalizedTime);
            return played;
        }

        [Simulate, After(Stages.Physics)]
        void Meet()
        {
            found.fistMet = Met(2);
            found.footMet = Met(0);
            found.headMet = Met(5);
            found.footUp = Physics.Raycast(transform.position + new Vector3(0, 1.4f, 0), Vector3.down, out RaycastHit top, 1.4f, ~0, QueryTriggerInteraction.Collide) ? top.distance : -1;
            found.solidMet = Physics.Raycast(transform.position + new Vector3(5, 5, 0), Vector3.left, out RaycastHit hit, 5f, ~0, QueryTriggerInteraction.Ignore) ? hit.distance : -1;
            log[Match.tick % log.Length] = found;
        }

        float Met(float up) =>
            Physics.Raycast(transform.position + new Vector3(5, up, 0), Vector3.left, out RaycastHit hit, 5f, ~0, QueryTriggerInteraction.Collide) ? hit.distance : -1;
    }
}
