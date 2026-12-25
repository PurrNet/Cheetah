using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Pulls another object's ball through a PurrRigidbody the Inspector gave it (`target`, set to the Tugged ball's in
    // Assets/Editor/Setup.cs): a reference to the entity that has the body, which purr bakes as any other reference
    // the Inspector fills. Each tick it reads the
    // ball's mass and velocity through it, and a command says a pull, which the next tick gives the ball at once
    // (ForceMode.Impulse); what it read is kept, for plain C# to read.
    public class Tugger : SimulatedIdentity
    {
        public PurrRigidbody target;
        public Vector3 pull;
        public Vector3 velocity;
        public float weight;
        public int tugs;

        [Command]
        public void Tug(Vector3 impulse, [Sender] PlayerID sender = default)
        {
            pull += impulse;
        }

        [Simulate]
        void Pull()
        {
            if (target == null)
                return;
            weight = target.mass;
            velocity = target.linearVelocity;
            if (pull.x != 0 || pull.y != 0 || pull.z != 0)
            {
                target.AddForce(pull, ForceMode.Impulse);
                pull = Vector3.zero;
                tugs += 1;
            }
        }
    }
}
