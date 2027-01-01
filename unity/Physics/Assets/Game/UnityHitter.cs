using UnityEngine;

namespace Yard
{
    // Hitter's twin in plain C#, whose clips Unity's own Animator plays: the clips set the fields of both
    public class UnityHitter : MonoBehaviour
    {
        public float power = 1;
        public int combo = 1;
        public bool blocking;
        public Stance stance;
        public Vector3 aim = new Vector3(1, 2, 3);

        public GameObject fist;
        public BoxCollider foot;
        public SphereCollider head;

        public Hitting Find() => new Hitting
        {
            fist = fist.activeSelf, foot = foot.enabled, trigger = head.isTrigger,
            power = power, combo = combo, blocking = blocking, stance = stance, aim = aim,
            fistMet = Met(2, QueryTriggerInteraction.Collide), footMet = Met(0, QueryTriggerInteraction.Collide),
            headMet = Met(5, QueryTriggerInteraction.Collide), solidMet = Met(5, QueryTriggerInteraction.Ignore),
            footUp = Physics.Raycast(transform.position + new Vector3(0, 1.4f, 0), Vector3.down, out RaycastHit top, 1.4f, ~0, QueryTriggerInteraction.Collide) ? top.distance : -1
        };

        float Met(float up, QueryTriggerInteraction triggers) =>
            Physics.Raycast(transform.position + new Vector3(5, up, 0), Vector3.left, out RaycastHit hit, 5f, ~0, triggers) ? hit.distance : -1;
    }
}
