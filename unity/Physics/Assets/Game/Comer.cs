using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // How an object of the Speeds scene comes at the crate to its right (Assets/Editor/SpeedsSetup.cs)
    public enum Comes
    {
        Waits,      // It's the crate
        Thrown,     // 3 m/s
        Slowed,     // 5 m/s, which its code makes 1 before the step that finds the two touching
        Pushed,     // ...which an impulse makes 2 there
        Sent,       // Kinematic, by MovePosition: 2 m/s
        SentOnce,   // ...once, at 5 m/s, by which it touches the crate
        SentSlower, // ...and at 1 m/s in the step that finds the touch
        SentFree,   // ...of a body that isn't kinematic
        Turned,     // By MoveRotation, its box to one side: 90 degrees a second
        Walks,      // A character that walks at 2 m/s (WalkingComer) from a crate that comes after it at 5...
        Follows,    // ...which is this
    }

    // How fast the two came together, as each heard it (`relativeVelocity`), the simulation's beside its twin of
    // Unity's own physics (UnityComer): Assets/Tests/Play/SpeedsTests.cs holds the two to each other
    public class Comer : SimulatedIdentity
    {
        public Comes way;
        public int ticks, heard;
        public Vector3 met;
        PurrRigidbody rb;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned() => rb = GetComponent<PurrRigidbody>();

        [Simulate]
        void Come()
        {
            ticks += 1;
            if (ticks == 1 && way == Comes.Thrown) rb.linearVelocity = Vector3.right * 3;
            if (ticks == 1 && (way == Comes.Slowed || way == Comes.Pushed || way == Comes.Follows)) rb.linearVelocity = Vector3.right * 5;
            if (ticks == 6 && way == Comes.Slowed) rb.linearVelocity = Vector3.right;
            if (ticks == 6 && way == Comes.Pushed) rb.AddForce(Vector3.left * 3, ForceMode.Impulse);
            if (way == Comes.Sent || way == Comes.SentFree) rb.MovePosition(rb.position + Vector3.right * 2 * Match.deltaTime);
            if (ticks == 5 && (way == Comes.SentOnce || way == Comes.SentSlower)) rb.MovePosition(rb.position + Vector3.right * 5 * Match.deltaTime);
            if (ticks == 6 && way == Comes.SentSlower) rb.MovePosition(rb.position + Vector3.right * Match.deltaTime);
            if (way == Comes.Turned) rb.MoveRotation(Quaternion.Euler(0, 90 * ticks * Match.deltaTime, 0));
        }

        [On<Events.Touched>]
        void OnCollisionEnter(Collision collision)
        {
            heard += 1;
            if (heard == 1) met = collision.relativeVelocity;
        }
    }
}
