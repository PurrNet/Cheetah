using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // A ball the game's own code pushes through the package's PurrRigidbody: GetComponent<PurrRigidbody>() is the body purr baked
    // from the object's. A command says the push,
    // which the next tick gives the ball at once (ForceMode.Impulse), divided by its mass as Unity's would be; what
    // the ball's velocity was as each tick began is kept, for plain C# to read.
    public class Kicker : SimulatedIdentity
    {
        public Vector3 push;
        public Vector3 velocity;
        public int kicks;

        [Command]
        public void Kick(Vector3 impulse, [Sender] PlayerID sender = default)
        {
            push += impulse;
        }

        [Simulate]
        void Push()
        {
            var rb = GetComponent<PurrRigidbody>();
            velocity = rb.linearVelocity;
            if (push.x != 0 || push.y != 0 || push.z != 0)
            {
                rb.AddForce(push, ForceMode.Impulse);
                push = Vector3.zero;
                kicks += 1;
            }
        }
    }
}
