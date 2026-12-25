using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A body its own code sends to a place over a step (PurrRigidbody2D.MovePosition and
    // MoveRotation, the Box2D package's Target). `kind` 0: a kinematic platform sent 5 cm along x a tick from its 10th
    // tick to its 69th, which takes the crate on it along; 1: a dynamic box, falling, sent a meter up on its 20th tick;
    // 2: a kinematic box its code sets going 1 m/s along x, sent a meter up and turned a quarter on its 30th tick; 3: a
    // dynamic box whose collider is a meter off its place, turned 22.5 degrees on its 30th tick, which turns it about its
    // centre. Where it was and how fast as it was sent, and where the step left it and how fast, are kept, for plain C#
    // to read. Its twin that UnityOnlyPhysics keeps Unity's does the same in plain C# (Moving2D).
    public class Mover2D : SimulatedIdentity
    {
        public int kind;
        public int ticks;
        public Vector2 sentFrom, sentSpeed, landed, landedSpeed;
        public float landedAngle;

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            var rb = GetComponent<PurrRigidbody2D>();
            int at = 10;
            if (kind == 1) at = 20;
            if (kind >= 2) at = 30;
            if (ticks == at + 1)
            {
                landed = rb.position;
                landedSpeed = rb.linearVelocity;
                landedAngle = rb.rotation;
            }
            if (kind == 2 && ticks == 1)
                rb.linearVelocity = new Vector2(1, 0);
            if (ticks == at)
            {
                sentFrom = rb.position;
                sentSpeed = rb.linearVelocity;
            }
            if (kind == 0 && ticks >= 10 && ticks < 70)
                rb.MovePosition(rb.position + Vector2.right * 0.05f);
            if (kind == 1 && ticks == at)
                rb.MovePosition(rb.position + Vector2.up);
            if (kind == 2 && ticks == at)
            {
                rb.MovePosition(rb.position + Vector2.up);
                rb.MoveRotation(90f);
            }
            if (kind == 3 && ticks == at)
                rb.MoveRotation(22.5f);
        }
    }
}
