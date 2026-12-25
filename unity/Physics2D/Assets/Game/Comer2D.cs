using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // How an object of the Speeds2D scene comes at the crate to its right (Assets/Editor/SpeedsSetup2D.cs)
    public enum Comes
    {
        Waits,      // It's the crate
        Thrown,     // 3 m/s
        Slowed,     // 5 m/s, which its code makes 1 before the step that finds the two touching
        Pushed,     // ...which a push makes 2 there
        Sent,       // Kinematic, by MovePosition: 2 m/s
        SentOnce,   // ...once, at 5 m/s, by which it touches the crate: it's still in the step that finds the touch
        SentSlower, // ...and at 1 m/s in that one
        SentFree,   // ...of a body that isn't kinematic
        Spun,       // A ball at 1 m/s that spins once a second
        Turned,     // Kinematic, by MoveRotation, a ball a meter under its middle: 90 degrees a second
    }

    // How fast the two came together where they touch, as each heard it (`relativeVelocity`), the simulation's beside its
    // twin of Unity's own physics (UnityComer2D): Assets/Tests/Play/Speeds2DTests.cs holds the two to each other
    public class Comer2D : SimulatedIdentity
    {
        public Comes way;
        public int ticks, heard;
        public Vector2 met;
        PurrRigidbody2D rb;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned()
        {
            rb = GetComponent<PurrRigidbody2D>();
        }

        [Simulate]
        void Come()
        {
            ticks += 1;
            if (ticks == 1 && way == Comes.Thrown) rb.linearVelocity = Vector2.right * 3;
            if (ticks == 1 && (way == Comes.Slowed || way == Comes.Pushed)) rb.linearVelocity = Vector2.right * 5;
            if (ticks == 1 && way == Comes.Spun)
            {
                rb.linearVelocity = Vector2.right;
                rb.angularVelocity = 360;
            }
            if (ticks == 6 && way == Comes.Slowed) rb.linearVelocity = Vector2.right;
            if (ticks == 6 && way == Comes.Pushed) rb.AddForce(Vector2.left * 3 * rb.mass, ForceMode2D.Impulse);
            if (way == Comes.Sent || way == Comes.SentFree) rb.MovePosition(rb.position + Vector2.right * 2 * Match.deltaTime);
            if (ticks == 5 && (way == Comes.SentOnce || way == Comes.SentSlower)) rb.MovePosition(rb.position + Vector2.right * 5 * Match.deltaTime);
            if (ticks == 6 && way == Comes.SentSlower) rb.MovePosition(rb.position + Vector2.right * Match.deltaTime);
            if (way == Comes.Turned) rb.MoveRotation(90 * ticks * Match.deltaTime);
        }

        [On<Events.Touched2D>]
        void OnCollisionEnter2D(Collision2D collision)
        {
            heard += 1;
            if (heard == 1) met = collision.relativeVelocity;
        }
    }
}
