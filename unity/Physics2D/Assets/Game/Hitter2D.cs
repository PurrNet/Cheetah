using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // What one layer of a figure's animator played in a tick
    public struct Playing2D
    {
        public int state, next; // Each one's full path hash, and 0 for no next
        public float time, nextAt, took, blended; // Its normalized time; the next one's seconds, and how long the blend is and has gone
    }

    // What a figure of the Hitboxes2D scene finds of itself in a tick, once its clips have set it
    public struct Hitting2D
    {
        public int at;
        public Playing2D first, over;
        public float cover; // The second layer's weight
        public bool fist, foot, trigger;
        public float footSize, footUp, headSize;
        public float fistMet, footMet, headMet; // How far off a ray from 5 meters along x meets it, or -1
    }

    // A figure of the Hitboxes2D scene (Assets/Editor/HitboxesSetup2D.cs), whose clips turn its hitboxes on and change
    // their sizes. Its animator goes to the state it's told
    public class Hitter2D : SimulatedIdentity
    {
        public GameObject fist;
        public BoxCollider2D foot;
        public CircleCollider2D head;
        [System.NonSerialized] public Hitting2D[] log = new Hitting2D[64]; // The last ticks', each at its tick's remainder
        public int told;

        PurrAnimator anim;
        float firstTook, overTook; // How long the last blend of each layer is
        Hitting2D found;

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
            found.footSize = foot.size.x;
            found.footUp = foot.offset.y;
            found.headSize = head.radius;
            found.trigger = head.isTrigger;
        }

        Playing2D Played(int layer, float took)
        {
            var state = anim.GetCurrentAnimatorStateInfo(layer);
            var played = new Playing2D { state = state.fullPathHash, time = state.normalizedTime };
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
            log[Match.tick % log.Length] = found;
        }

        float Met(float up)
        {
            Vector2 at = transform.position;
            var hit = Physics2D.Raycast(at + new Vector2(5, up), Vector2.left, 5f);
            return hit ? hit.distance : -1;
        }
    }
}
