using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // What the Made scene's Rink spawns (Assets/Editor/MadeSetup.cs): its place and speed as it began
    [RequireComponent(typeof(PurrRigidbody))]
    public class Disc : SimulatedIdentity
    {
        public Vector3 beganAt, beganSpeed;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned()
        {
            var body = GetComponent<PurrRigidbody>();
            beganAt = body.position;
            beganSpeed = body.linearVelocity;
        }

        public float Fling(Vector3 speed)
        {
            var body = GetComponent<PurrRigidbody>();
            body.useGravity = false;
            body.linearVelocity += speed;
            return body.linearVelocity.x;
        }
    }
}
