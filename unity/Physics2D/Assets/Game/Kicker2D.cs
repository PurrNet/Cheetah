using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A box the game's own code pushes and turns through the package's PurrRigidbody2D: GetComponent<PurrRigidbody2D>() is the body
    // purr baked from the object's. A command says
    // the push and the twist, which the next tick gives the box at once (ForceMode2D.Impulse), divided by its mass and
    // its inertia as Unity's own 2D physics would; what the box's velocity, turning speed and rotation were as each
    // tick began are kept, in Unity's units (degrees), for plain C# to read.
    public class Kicker2D : SimulatedIdentity
    {
        public Vector2 push;
        public float twist;
        public Vector2 velocity;
        public float spin;
        public float rotation;
        public int kicks;

        [Command]
        public void Kick(Vector2 impulse, float torque, [Sender] PlayerID sender = default)
        {
            push += impulse;
            twist += torque;
        }

        [Simulate]
        void Push()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            velocity = rb.linearVelocity;
            spin = rb.angularVelocity;
            rotation = rb.rotation;
            if (push.x != 0 || push.y != 0 || twist != 0)
            {
                rb.AddForce(push, ForceMode2D.Impulse);
                rb.AddTorque(twist, ForceMode2D.Impulse);
                push = Vector2.zero;
                twist = 0;
                kicks += 1;
            }
        }
    }
}
