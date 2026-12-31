using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A ball of the Bodies scene (Assets/Editor/BodiesSetup.cs) that the game's own code pushes through the package's
    // PurrRigidbody. Push passes the bound body to a helper. The object has no Rigidbody of
    // Unity's. As Kicker does through Unity's: a command says the push, which the next
    // tick gives the ball at once, divided by its mass; what its velocity was as each tick began is kept, for plain C#.
    public class Puck : SimulatedIdentity
    {
        public Vector3 push;
        public Vector3 velocity;
        public int kicks;
        public float spawnMass;

        [On<Events.Spawned>]
        static void ReadMass(Puck puck, PurrRigidbody body) => puck.spawnMass = body.mass;

        [Command]
        public void Kick(Vector3 impulse, [Sender] PlayerID sender = default)
        {
            push += impulse;
        }

        [Simulate]
        void Push(PurrRigidbody rb)
        {
            velocity = rb.linearVelocity;
            if (push.x != 0 || push.y != 0 || push.z != 0)
            {
                Apply(body: rb, impulse: push);
                rb.maxAngularVelocity = 12;
                push = Vector3.zero;
                kicks += 1;
            }
        }

        static void Apply(PurrRigidbody body, Vector3 impulse)
        {
            body.AddForce(impulse, ForceMode.Impulse);
        }
    }
}
