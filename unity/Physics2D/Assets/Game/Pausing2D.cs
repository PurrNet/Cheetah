using UnityEngine;

namespace Yard2D
{
    // Pauser2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, doing the same on the same
    // fixed steps, as Unity's own 2D physics takes Freeze Position and `simulated`. Unity steps its physics after each
    // FixedUpdate: so each step's code sees what the steps before it made and changes the step after it, as the
    // simulation's code does in its tick.
    public class Pausing2D : MonoBehaviour
    {
        public int kind;
        public int steps;
        public Vector2 start, at1, going1, at2, going2;
        public bool simulated1, simulated2;
        public int frozen1, frozen2;

        void FixedUpdate()
        {
            var rb = GetComponent<Rigidbody2D>();
            steps += 1;
            if (steps == 1)
                start = rb.position;
            if (steps == (kind == 3 ? 19 : 30))
            {
                at1 = rb.position - start;
                going1 = rb.linearVelocity;
                simulated1 = rb.simulated;
                frozen1 = (int)rb.constraints;
            }
            if (steps == (kind == 3 ? 40 : 50))
            {
                at2 = rb.position - start;
                going2 = rb.linearVelocity;
                simulated2 = rb.simulated;
                frozen2 = (int)rb.constraints;
            }
            if (kind == 0 && steps == 10)
                rb.linearVelocity = new Vector2(3, 2);
            if (kind == 1 && steps == 10)
            {
                rb.constraints = RigidbodyConstraints2D.FreezePositionY | RigidbodyConstraints2D.FreezeRotation;
                rb.linearVelocity = new Vector2(1, -5);
            }
            if (kind == 1 && steps == 31)
                rb.constraints &= ~RigidbodyConstraints2D.FreezePositionY;
            if (kind == 2 && steps == 10)
                rb.linearVelocity = new Vector2(2, 1);
            if (kind == 2 && steps == 20)
                rb.simulated = false;
            if (kind == 2 && steps == 25)
                rb.linearVelocity = new Vector2(0, 2);
            if (kind == 2 && steps == 40)
                rb.simulated = true;
            if (kind == 3 && steps == 20)
                rb.simulated = true;
        }
    }
}
