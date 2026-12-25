using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A coin the falling ball passes through: a BoxCollider with Is Trigger and no PurrRigidbody, which purr bakes into a
    // static sensor. Its OnTriggerEnter, marked, is the simulation's: sent once as the ball comes into it, handed the
    // ball's collider; its OnTriggerExit once as
    // the ball leaves. Unity never calls either: the post-processor renames every marked method.
    public class Coin : SimulatedIdentity
    {
        public int picked, left;
        public Vector3 pickedAt; // where the collider that came in was: the ball's

        [On<Events.Touched>]
        void OnTriggerEnter(Collider other)
        {
            picked += 1;
            pickedAt = other.transform.position;
        }

        [On<Events.Parted>]
        void OnTriggerExit(Collider other) => left += 1;
    }
}
