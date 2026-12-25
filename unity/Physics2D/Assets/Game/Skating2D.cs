using UnityEngine;

namespace Yard2D
{
    // Skater2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, doing the same on the same
    // fixed steps with Unity's own 2D physics, which steps after each FixedUpdate
    public class Skating2D : MonoBehaviour
    {
        public int kind, steps;
        public PhysicsMaterial2D ice;
        public float friction, bounciness;
        public Vector2 start, went;

        void FixedUpdate()
        {
            var rb = GetComponent<Rigidbody2D>();
            steps += 1;
            if (steps == 5)
            {
                var own = GetComponent<Collider2D>();
                own.sharedMaterial = kind == 0 ? ice : new PhysicsMaterial2D { friction = 1 };
                rb.linearVelocity = new Vector2(4, 0);
                start = rb.position;
                friction = own.sharedMaterial.friction;
                bounciness = own.sharedMaterial.bounciness;
            }
            if (steps == 90)
                went = rb.position - start;
        }
    }
}
