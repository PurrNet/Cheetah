using UnityEngine;

namespace Yard2D
{
    // Mover2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, sending it to the same places
    // on the same fixed steps through Unity's own Rigidbody2D.MovePosition and MoveRotation.
    public class Moving2D : MonoBehaviour
    {
        public int kind;
        public int steps;
        public Vector2 sentFrom, sentSpeed, landed, landedSpeed;
        public float landedAngle;

        void FixedUpdate()
        {
            steps += 1;
            var rb = GetComponent<Rigidbody2D>();
            int at = kind == 0 ? 10 : kind == 1 ? 20 : 30;
            if (steps == at + 1)
            {
                landed = rb.position;
                landedSpeed = rb.linearVelocity;
                landedAngle = rb.rotation;
            }
            if (kind == 2 && steps == 1)
                rb.linearVelocity = new Vector2(1, 0);
            if (steps == at)
            {
                sentFrom = rb.position;
                sentSpeed = rb.linearVelocity;
            }
            if (kind == 0 && steps >= 10 && steps < 70)
                rb.MovePosition(rb.position + Vector2.right * 0.05f);
            if (kind == 1 && steps == at)
                rb.MovePosition(rb.position + Vector2.up);
            if (kind == 2 && steps == at)
            {
                rb.MovePosition(rb.position + Vector2.up);
                rb.MoveRotation(90f);
            }
            if (kind == 3 && steps == at)
                rb.MoveRotation(22.5f);
        }
    }
}
