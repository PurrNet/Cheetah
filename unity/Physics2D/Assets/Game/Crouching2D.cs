using UnityEngine;

namespace Yard2D
{
    // Croucher2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, doing the same on the same
    // fixed steps with Unity's own 2D physics, which steps after each FixedUpdate
    public class Crouching2D : MonoBehaviour
    {
        public int kind, steps;
        public Vector2 offset, center, start, went;

        void FixedUpdate()
        {
            var rb = GetComponent<Rigidbody2D>();
            steps += 1;
            if (steps == 1)
            {
                start = rb.position;
                rb.linearVelocity = new Vector2(4, 0);
            }
            if (steps == 5 && kind == 0)
                GetComponent<Collider2D>().offset = new Vector2(0, -0.6f);
            if (steps == 7)
            {
                offset = GetComponent<Collider2D>().offset;
                center = rb.worldCenterOfMass - rb.position;
            }
            if (steps == 60)
                went = rb.position - start;
        }
    }
}
