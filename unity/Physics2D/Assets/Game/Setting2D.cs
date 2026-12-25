using UnityEngine;

namespace Yard2D
{
    // Setter2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, doing the same on the same
    // fixed steps, as Unity's own 2D physics takes IgnoreCollision, IgnoreLayerCollision, mass and inertia.
    public class Setting2D : MonoBehaviour
    {
        public int kind;
        public int steps;
        public Vector2 start, at, going, going2;
        public bool apart;
        public float mass1, inertia1, mass2, inertia2, mass3, inertia3, spin3;

        void FixedUpdate()
        {
            var rb = GetComponent<Rigidbody2D>();
            steps += 1;
            if (steps == 1)
            {
                start = rb.position;
                mass1 = rb.mass;
                inertia1 = rb.inertia;
            }
            if (steps == 11)
            {
                mass2 = rb.mass;
                inertia2 = rb.inertia;
                going2 = rb.linearVelocity;
            }
            if (steps == 21)
            {
                mass3 = rb.mass;
                inertia3 = rb.inertia;
                spin3 = rb.angularVelocity;
            }
            if (steps == 30)
            {
                at = rb.position - start;
                going = rb.linearVelocity;
            }
            if (kind == 0)
            {
                var floor = Physics2D.OverlapPoint(start + new Vector2(1.5f, -0.5f));
                var mine = GetComponent<Collider2D>();
                if (steps == 10 && floor != null)
                    Physics2D.IgnoreCollision(mine, floor);
                apart = floor != null && Physics2D.GetIgnoreCollision(floor, mine);
            }
            if (kind == 1)
            {
                if (steps == 10)
                    Physics2D.IgnoreLayerCollision(9, 0);
                apart = Physics2D.GetIgnoreLayerCollision(0, 9);
            }
            if (kind == 2 && steps == 10)
            {
                rb.mass = 4;
                rb.AddForce(new Vector2(8, 0), ForceMode2D.Impulse);
            }
            if (kind == 2 && steps == 20)
            {
                rb.inertia = 0.5f;
                rb.AddTorque(1, ForceMode2D.Impulse);
            }
            if (kind == 3 && steps == 10)
                rb.AddForce(new Vector2(1, 0), ForceMode2D.Impulse);
            if (kind == 3 && steps == 20)
            {
                rb.inertia = 0.25f;
                rb.AddTorque(1, ForceMode2D.Impulse);
            }
        }
    }
}
