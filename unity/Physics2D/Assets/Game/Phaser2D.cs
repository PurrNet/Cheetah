using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A body whose own code makes its collider a trigger, or solid: kind 0 stands on its floor, of the slippery material,
    // and is made a trigger on its tenth tick, and falls through; kind 1 falls as a trigger from two meters over its floor,
    // is made solid on its fifth, and lands; kind 2, a trigger with no gravity half in its floor, is made solid and given
    // gravity on its sixth, and is pushed out onto the floor. What `isTrigger` reads before and after, the friction and
    // bounciness its collider reads, the 2D messages it hears and the ticks they come on, and where it is on its 30th
    // tick (kind 0) or its 50th, which the tests hold to what Unity's own does beside it (Phasing2D).
    public class Phaser2D : SimulatedIdentity
    {
        public int kind, ticks, touches, partings, entered, left, touchedAt, partedAt, enteredAt, leftAt;
        public bool before, after;
        public float friction, bounciness;
        public Vector2 start, at;

        [Simulate]
        void FixedUpdate()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            ticks += 1;
            if (ticks == 1)
                start = rb.position;
            if (ticks == (kind == 0 ? 30 : 50))
                at = rb.position - start;
            if (ticks == (kind == 0 ? 10 : kind == 1 ? 5 : 6))
            {
                var own = GetComponent<Collider2D>();
                before = own.isTrigger;
                own.isTrigger = kind == 0;
                after = own.isTrigger;
                rb.gravityScale = 1;
                friction = own.friction;
                bounciness = own.bounciness;
            }
        }

        [On<Events.Touched2D>]
        void OnCollisionEnter2D(Collision2D collision)
        {
            touches += 1;
            touchedAt = ticks;
        }

        [On<Events.Parted2D>]
        void OnCollisionExit2D(Collision2D collision)
        {
            partings += 1;
            partedAt = ticks;
        }

        [On<Events.Touched2D>]
        void OnTriggerEnter2D(Collider2D other)
        {
            entered += 1;
            enteredAt = ticks;
        }

        [On<Events.Parted2D>]
        void OnTriggerExit2D(Collider2D other)
        {
            left += 1;
            leftAt = ticks;
        }
    }
}
