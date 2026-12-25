using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A body its own code freezes along an axis or takes out of the physics (Freeze Position
    // and `simulated`), which keeps where it is and how fast it goes at two ticks. `kind` 0, Railed: Freeze Position X
    // from the Inspector, sent (3, 2) in its 10th tick. 1, Held: frozen along y with Freeze Rotation in its 10th tick as
    // it falls and sent (1, -5), freed along y in its 31st. 2, Paused: no gravity, sent (2, 1) in its 10th tick, out of
    // the physics in its 20th, sent (0, 2) in its 25th while out, back in its 40th. 3, Ghost: Simulated off in the
    // Inspector, put in by its code in its 20th tick. Its twin that UnityOnlyPhysics keeps Unity's does the same in
    // plain C# (Pausing2D).
    public class Pauser2D : SimulatedIdentity
    {
        public int kind;
        public int ticks;
        public Vector2 start, at1, going1, at2, going2;
        public bool simulated1, simulated2;
        public int frozen1, frozen2;

        [Simulate]
        void FixedUpdate()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            ticks += 1;
            if (ticks == 1)
                start = rb.position;
            // What it is as this tick begins, before the code below changes it
            if (ticks == (kind == 3 ? 19 : 30))
            {
                at1 = rb.position - start;
                going1 = rb.linearVelocity;
                simulated1 = rb.simulated;
                frozen1 = (int)rb.constraints;
            }
            if (ticks == (kind == 3 ? 40 : 50))
            {
                at2 = rb.position - start;
                going2 = rb.linearVelocity;
                simulated2 = rb.simulated;
                frozen2 = (int)rb.constraints;
            }
            if (kind == 0 && ticks == 10)
                rb.linearVelocity = new Vector2(3, 2);
            if (kind == 1 && ticks == 10)
            {
                rb.constraints = RigidbodyConstraints2D.FreezePositionY | RigidbodyConstraints2D.FreezeRotation;
                rb.linearVelocity = new Vector2(1, -5);
            }
            if (kind == 1 && ticks == 31)
                rb.constraints &= ~RigidbodyConstraints2D.FreezePositionY;
            if (kind == 2 && ticks == 10)
                rb.linearVelocity = new Vector2(2, 1);
            if (kind == 2 && ticks == 20)
                rb.simulated = false;
            if (kind == 2 && ticks == 25)
                rb.linearVelocity = new Vector2(0, 2);
            if (kind == 2 && ticks == 40)
                rb.simulated = true;
            if (kind == 3 && ticks == 20)
                rb.simulated = true;
        }
    }
}
