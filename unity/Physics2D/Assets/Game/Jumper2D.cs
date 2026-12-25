using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A crate by a one-way platform: on its `jumpAt`th tick its own code sends it on at
    // `jump` meters a second, a kilogram pushed through its PurrRigidbody2D, up through a platform it then lands on, or
    // left through a wall one-way to its left. The highest it has been is kept, for plain C# to read. Its twin that
    // UnityOnlyPhysics keeps Unity's does the same in plain C# (Jumping2D).
    public class Jumper2D : SimulatedIdentity
    {
        public int jumpAt = 20;
        public Vector2 jump = new Vector2(0, 10);
        public int ticks;
        public float highest = -1000;

        [Simulate]
        void Jump()
        {
            ticks += 1;
            if (ticks == jumpAt)
                GetComponent<PurrRigidbody2D>().AddForce(jump, ForceMode2D.Impulse);
            highest = Mathf.Max(highest, GetComponent<PurrRigidbody2D>().position.y);
        }
    }
}
