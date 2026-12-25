using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A coin the falling ball passes through: a BoxCollider2D with Is Trigger and no PurrRigidbody2D, which purr bakes into
    // a static sensor. Its OnTriggerEnter2D, marked, is the simulation's: sent once as the ball comes into it, handed the
    // ball's collider; its OnTriggerExit2D once
    // as the ball leaves. Unity never calls either: the post-processor renames every marked method.
    public class Coin2D : SimulatedIdentity
    {
        public int picked, left;
        public Vector2 pickedAt; // where the collider that came in was: the ball's

        [On<Events.Touched2D>]
        void OnTriggerEnter2D(Collider2D other)
        {
            picked += 1;
            pickedAt = other.transform.position;
        }

        [On<Events.Parted2D>]
        void OnTriggerExit2D(Collider2D other) => left += 1;
    }
}
