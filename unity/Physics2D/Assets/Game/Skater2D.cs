using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A box half a meter across at rest on a floor of its own, both of Unity's default material, whose own code gives
    // its collider another on its 5th tick and pushes it along at 4 meters a second: kind 0 the slippery material the
    // Inspector set in `ice` (Slippery, a friction of 0.1), kind 1 one it makes there with a friction of 1. What its
    // collider reads after, and how far it went by its 90th tick, which the tests hold to what Unity's own does beside
    // it (Skating2D)
    public class Skater2D : SimulatedIdentity
    {
        public int kind, ticks;
        public PhysicsMaterial2D ice;
        public float friction, bounciness;
        public Vector2 start, went;

        [Simulate]
        void FixedUpdate()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            ticks += 1;
            if (ticks == 5)
            {
                var own = GetComponent<Collider2D>();
                own.sharedMaterial = kind == 0 ? ice : new PhysicsMaterial2D { friction = 1 };
                rb.linearVelocity = new Vector2(4, 0);
                start = rb.position;
                friction = own.sharedMaterial.friction;
                bounciness = own.sharedMaterial.bounciness;
            }
            if (ticks == 90)
                went = rb.position - start;
        }
    }
}
