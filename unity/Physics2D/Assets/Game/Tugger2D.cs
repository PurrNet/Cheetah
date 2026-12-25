using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Pulls another object's box through a PurrRigidbody2D the Inspector gave it (`target`, set to the Tugged box's in
    // Assets/Editor/Setup.cs): a reference to the entity that has the body, which purr bakes as any other reference
    // the Inspector fills. Each tick it reads the
    // box's angular damping and velocity through it, and a command says a pull, which the next tick gives the box at
    // once (ForceMode2D.Impulse); what it read is kept, for plain C# to read.
    public class Tugger2D : SimulatedIdentity
    {
        public PurrRigidbody2D target;
        public Vector2 pull;
        public Vector2 velocity;
        public float damping;
        public int tugs;

        [Command]
        public void Tug(Vector2 impulse, [Sender] PlayerID sender = default)
        {
            pull += impulse;
        }

        [Simulate]
        void Pull()
        {
            if (target == null)
                return;
            damping = target.angularDamping;
            velocity = target.linearVelocity;
            if (pull.x != 0 || pull.y != 0)
            {
                target.AddForce(pull, ForceMode2D.Impulse);
                pull = Vector2.zero;
                tugs += 1;
            }
        }
    }
}
