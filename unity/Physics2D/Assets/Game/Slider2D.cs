using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // What a box hears of a collider of several pieces (Assets/Editor/PiecesSetup2D.cs), beside its twin of Unity's own
    // (UnitySlider2D): how many times it was told that it came to the collider and that it left it, solid or a trigger, and
    // the most contacts it was handed. It keeps to its `speed`; on its 30th tick one turns off what it's on, and one passes
    // through it from then on.
    public class Slider2D : SimulatedIdentity
    {
        public Collider2D under;
        public float speed;
        public bool turnsOff, ignores;
        public int ticks;
        public int enters, exits, stays, gaps, most, zoneEnters, zoneExits, zoneStays;
        public int lastStay = -1;
        public bool touching;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            var body = GetComponent<PurrRigidbody2D>();
            if (speed != 0)
                body.linearVelocity = new Vector2(speed, body.linearVelocity.y);
            if (ticks == 29)
                touching = GetComponent<BoxCollider2D>().IsTouching(under);
            if (ticks != 30)
                return;
            if (turnsOff)
                under.enabled = false;
            if (ignores)
                Physics2D.IgnoreCollision(GetComponent<BoxCollider2D>(), under);
        }

        [On<Events.Touched2D>]
        void OnCollisionEnter2D(Collision2D collision)
        {
            enters += 1;
            if (collision.contactCount > most) most = collision.contactCount;
        }

        [On<Events.Touched2D>]
        void OnCollisionStay2D(Collision2D collision)
        {
            if (stays > 0 && ticks != lastStay + 1) gaps += 1;
            lastStay = ticks;
            stays += 1;
            if (collision.contactCount > most) most = collision.contactCount;
        }

        [On<Events.Parted2D>]
        void OnCollisionExit2D(Collision2D collision) => exits += 1;

        [On<Events.Touched2D>]
        void OnTriggerEnter2D(Collider2D other) => zoneEnters += 1;

        [On<Events.Touched2D>]
        void OnTriggerStay2D(Collider2D other) => zoneStays += 1;

        [On<Events.Parted2D>]
        void OnTriggerExit2D(Collider2D other) => zoneExits += 1;
    }
}
