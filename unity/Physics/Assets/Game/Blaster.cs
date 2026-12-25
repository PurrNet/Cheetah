using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A blast in simulated code, as the corpus's barrel writes one (Racing/ExplosiveBarrel.cs): on its fortieth tick
    // every body an overlap finds in reach is pushed away with the four-argument AddExplosionForce (ForceMode.Force),
    // another object's body through the World.
    // Beside it UnityBlaster gives the same blast to twins that UnityOnlyPhysics keeps Unity's own, which the tests hold
    // what this one's crates do to. How many it pushed is kept, for plain C# to read.
    public class Blaster : SimulatedIdentity
    {
        public float force = 400f;
        public float radius = 8f;
        public float upwards = 1f;
        public int ticks;
        public int pushed;

        [Simulate]
        void Fuse()
        {
            ticks += 1;
            if (ticks != 40)
                return;
            foreach (Collider hit in Physics.OverlapSphere(transform.position, radius))
            {
                PurrRigidbody body = hit.GetComponent<PurrRigidbody>();
                if (body != null)
                {
                    body.AddExplosionForce(force, transform.position, radius, upwards);
                    pushed += 1;
                }
            }
        }
    }
}
