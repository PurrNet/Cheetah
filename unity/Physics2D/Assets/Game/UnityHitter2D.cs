using UnityEngine;

namespace Yard2D
{
    // Hitter2D's twin in plain C#, whose clips Unity's own Animator plays
    public class UnityHitter2D : MonoBehaviour
    {
        public GameObject fist;
        public BoxCollider2D foot;
        public CircleCollider2D head;

        public Hitting2D Find() => new Hitting2D
        {
            fist = fist.activeSelf, foot = foot.enabled, footSize = foot.size.x, footUp = foot.offset.y, headSize = head.radius, trigger = head.isTrigger,
            fistMet = Met(2), footMet = Met(0), headMet = Met(5)
        };

        float Met(float up)
        {
            var hit = Physics2D.Raycast((Vector2)transform.position + new Vector2(5, up), Vector2.left, 5f);
            return hit ? hit.distance : -1;
        }
    }
}
