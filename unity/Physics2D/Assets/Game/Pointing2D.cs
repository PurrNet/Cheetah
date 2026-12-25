using UnityEngine;

namespace Yard2D
{
    // Pointer2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, pushing it and reading it
    // on the same fixed steps through Unity's own Rigidbody2D.
    public class Pointing2D : MonoBehaviour
    {
        public int kind;
        public int steps;
        public Vector2 speed, place, point, relative, center, worldCenter, firstPlace;
        public float spin, angle, firstAngle;

        void FixedUpdate()
        {
            steps += 1;
            var rb = GetComponent<Rigidbody2D>();
            if (steps == 1)
            {
                firstPlace = rb.position;
                firstAngle = rb.rotation;
            }
            if (steps == 2 && kind == 5)
                rb.rotation = 22.5f;
            if (steps == 2 && kind == 3)
            {
                rb.linearVelocity = new Vector2(1, 0);
                rb.angularVelocity = 90;
            }
            if (steps == 3 && kind == 0)
                rb.AddForceAtPosition(new Vector2(0, 10), rb.position + new Vector2(0.5f, 0), ForceMode2D.Impulse);
            if (steps == 3 && kind == 1)
                rb.AddForceAtPosition(new Vector2(0, 10), rb.position + new Vector2(0.5f, 0));
            if (steps == 3 && kind == 2)
                rb.AddForceAtPosition(new Vector2(0, 5), rb.position, ForceMode2D.Impulse);
            if (steps == 4)
            {
                speed = rb.linearVelocity;
                spin = rb.angularVelocity;
            }
            if (steps == 5)
            {
                place = rb.position;
                angle = rb.rotation;
                point = rb.GetPointVelocity(rb.position);
                relative = rb.GetRelativePointVelocity(Vector2.zero);
                center = rb.centerOfMass;
                worldCenter = rb.worldCenterOfMass;
            }
        }
    }
}
