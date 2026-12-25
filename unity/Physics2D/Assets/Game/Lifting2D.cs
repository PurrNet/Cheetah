using UnityEngine;

namespace Yard2D
{
    // Lifter2D's twin, on a collider UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, moving it by its
    // Transform the same way on the same fixed steps, as Unity's own 2D physics takes a collider with no Rigidbody2D.
    public class Lifting2D : MonoBehaviour
    {
        public int kind;
        public int steps;

        void FixedUpdate()
        {
            steps += 1;
            if (kind == 0 && steps >= 10 && steps < 60)
                transform.position += new Vector3(0, 0.02f, 0);
            if (kind == 1 && steps >= 10 && steps < 30)
                transform.position += new Vector3(0.05f, 0, 0);
            if (kind == 2 && steps >= 10 && steps < 35)
                transform.position += new Vector3(0, -0.02f, 0);
            if (kind == 3 && steps >= 10 && steps < 20)
                transform.rotation = Quaternion.Euler(0, 0, steps - 9);
        }
    }
}
