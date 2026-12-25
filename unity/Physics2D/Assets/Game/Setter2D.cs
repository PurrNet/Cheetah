using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A body whose own code sets it apart from what it rests on, or makes it heavier (unity-physics2d pieces 19 to 21:
    // Physics2D.IgnoreCollision, IgnoreLayerCollision, and a PurrRigidbody2D's mass and inertia). `kind` 0, Parted: a box at
    // rest on a floor of its own, which it finds (OverlapPoint) and never touches again from its 10th tick. 1, Phased:
    // the same on layer 9, which its code sets apart from Default, its floor's, in its 10th tick. 2, Weighed: no gravity,
    // a Mass of 2 in the Inspector; set to weigh 4 and pushed by 8 along x in its 10th tick, its inertia set to 0.5 and
    // turned by 1 in its 20th. 3, Automatic: no gravity, Use Auto Mass with a box of density 2; pushed by 1 along x in
    // its 10th tick, its inertia set to 0.25 and turned by 1 in its 20th. What it reads is kept as its 1st, 11th, 21st
    // and 30th ticks begin. Its twin that UnityOnlyPhysics keeps Unity's does the same in plain C# (Setting2D).
    public class Setter2D : SimulatedIdentity
    {
        public int kind;
        public int ticks;
        public Vector2 start, at, going, going2;
        public bool apart;
        public float mass1, inertia1, mass2, inertia2, mass3, inertia3, spin3;

        [Simulate]
        void FixedUpdate()
        {
            var rb = GetComponent<PurrRigidbody2D>();
            ticks += 1;
            if (ticks == 1)
            {
                start = rb.position;
                mass1 = rb.mass;
                inertia1 = rb.inertia;
            }
            if (ticks == 11)
            {
                mass2 = rb.mass;
                inertia2 = rb.inertia;
                going2 = rb.linearVelocity;
            }
            if (ticks == 21)
            {
                mass3 = rb.mass;
                inertia3 = rb.inertia;
                spin3 = rb.angularVelocity;
            }
            if (ticks == 30)
            {
                at = rb.position - start;
                going = rb.linearVelocity;
            }
            if (kind == 0)
            {
                // A point of its floor's, a meter and a half to its right
                var floor = Physics2D.OverlapPoint(start + new Vector2(1.5f, -0.5f));
                var mine = GetComponent<Collider2D>();
                if (ticks == 10 && floor != null)
                    Physics2D.IgnoreCollision(mine, floor);
                apart = floor != null && Physics2D.GetIgnoreCollision(floor, mine);
            }
            if (kind == 1)
            {
                if (ticks == 10)
                    Physics2D.IgnoreLayerCollision(9, 0);
                apart = Physics2D.GetIgnoreLayerCollision(0, 9);
            }
            if (kind == 2 && ticks == 10)
            {
                rb.mass = 4;
                rb.AddForce(new Vector2(8, 0), ForceMode2D.Impulse);
            }
            if (kind == 2 && ticks == 20)
            {
                rb.inertia = 0.5f;
                rb.AddTorque(1, ForceMode2D.Impulse);
            }
            if (kind == 3 && ticks == 10)
                rb.AddForce(new Vector2(1, 0), ForceMode2D.Impulse);
            if (kind == 3 && ticks == 20)
            {
                rb.inertia = 0.25f;
                rb.AddTorque(1, ForceMode2D.Impulse);
            }
        }
    }
}
