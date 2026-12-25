using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // The Speeds scene's character, which walks at 2 m/s from a crate that comes after it (Comes.Walks): a class of its own,
    // since an object whose class asks for a body and a controller would have both. It hears as Comer does.
    public class WalkingComer : SimulatedIdentity
    {
        public int heard;
        public Vector3 met;
        PurrCharacterController controller;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned() => controller = GetComponent<PurrCharacterController>();

        [Simulate]
        void Walk() => controller.Move(Vector3.right * 2 * Match.deltaTime);

        [On<Events.Touched>]
        void OnCollisionEnter(Collision collision)
        {
            heard += 1;
            if (heard == 1) met = collision.relativeVelocity;
        }
    }
}
