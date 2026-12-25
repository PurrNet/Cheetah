using UnityEngine;

namespace Yard2D
{
    // Phaser2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, doing the same on the same
    // fixed steps with Unity's own 2D physics, which steps after each FixedUpdate, so a message that step sends is
    // counted on the step its FixedUpdate counted.
    public class Phasing2D : MonoBehaviour
    {
        public int kind, steps, touches, partings, entered, left, touchedAt, partedAt, enteredAt, leftAt;
        public bool before, after;
        public float friction, bounciness;
        public Vector2 start, at;

        void FixedUpdate()
        {
            var rb = GetComponent<Rigidbody2D>();
            steps += 1;
            if (steps == 1)
                start = rb.position;
            if (steps == (kind == 0 ? 30 : 50))
                at = rb.position - start;
            if (steps == (kind == 0 ? 10 : kind == 1 ? 5 : 6))
            {
                var own = GetComponent<Collider2D>();
                before = own.isTrigger;
                own.isTrigger = kind == 0;
                after = own.isTrigger;
                rb.gravityScale = 1;
                friction = own.friction;
                bounciness = own.bounciness;
            }
        }

        void OnCollisionEnter2D(Collision2D collision)
        {
            touches += 1;
            touchedAt = steps;
        }

        void OnCollisionExit2D(Collision2D collision)
        {
            partings += 1;
            partedAt = steps;
        }

        void OnTriggerEnter2D(Collider2D other)
        {
            entered += 1;
            enteredAt = steps;
        }

        void OnTriggerExit2D(Collider2D other)
        {
            left += 1;
            leftAt = steps;
        }
    }
}
