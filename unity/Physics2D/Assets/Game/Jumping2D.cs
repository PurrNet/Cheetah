using UnityEngine;

namespace Yard2D
{
    // Jumper2D's twin, on the crate UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, sending the crate on at
    // `jump` meters a second on its `jumpAt`th fixed step, through a one-way platform or wall that Unity's own 2D physics
    // lets it through.
    public class Jumping2D : MonoBehaviour
    {
        public int jumpAt = 20;
        public Vector2 jump = new Vector2(0, 10);
        public int steps;
        public float highest = -1000;

        void FixedUpdate()
        {
            steps += 1;
            var body = GetComponent<Rigidbody2D>();
            if (steps == jumpAt)
                body.AddForce(jump, ForceMode2D.Impulse);
            highest = Mathf.Max(highest, body.position.y);
        }
    }
}
