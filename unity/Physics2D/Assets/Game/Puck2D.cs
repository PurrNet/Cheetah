using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A disc of the Bodies2D scene (Assets/Editor/Bodies2DSetup.cs) that the game's own code pushes and turns through
    // the package's PurrRigidbody2D: GetComponent<PurrRigidbody2D>() is the body purr baked from the object's, which has
    // no Rigidbody2D of Unity's. As Kicker2D does through Unity's: a command says the push
    // and the twist, which the next tick gives the disc at once, divided by its mass and its inertia; what its velocity
    // and turning speed were as each tick began are kept, in Unity's units (degrees), for plain C# to read.
    public class Puck2D : SimulatedIdentity
    {
        public Vector2 push;
        public float twist;
        public Vector2 velocity;
        public float spin;
        public float weight;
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
            weight = rb.mass;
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
