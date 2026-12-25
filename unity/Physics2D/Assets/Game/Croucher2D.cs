using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A box a meter across with no gravity, pushed right at 4 meters a second on its 1st tick toward a bar whose bottom
    // is 0.3 under its top: kind 0 crouches on its 5th, its own code moving its collider's offset 0.6 down, and goes
    // under; kind 1 stands, and stops at the bar. Its offset read back and its body's center of mass from where the body
    // is, on its 7th tick, and how far it went by its 60th, which the tests hold to what Unity's own does beside it
    // (Crouching2D)
    public class Croucher2D : SimulatedIdentity
    {
        public int kind, ticks;
        public Vector2 offset, center, start, went;

        [Simulate]
        void FixedUpdate()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            ticks += 1;
            if (ticks == 1)
            {
                start = rb.position;
                rb.linearVelocity = new Vector2(4, 0);
            }
            if (ticks == 5 && kind == 0)
                GetComponent<Collider2D>().offset = new Vector2(0, -0.6f);
            if (ticks == 7)
            {
                offset = GetComponent<Collider2D>().offset;
                center = rb.worldCenterOfMass - rb.position;
            }
            if (ticks == 60)
                went = rb.position - start;
        }
    }
}
