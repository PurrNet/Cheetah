using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A collider with no PurrRigidbody2D that its own code moves by its Transform, with a crate at rest on it
    // (the Box2D glue's StaticAtTransform). `kind` 0: up 2 cm a tick from its 10th tick to its
    // 59th, which lifts the crate a meter; 1: along x 5 cm a tick from its 10th to its 29th, which leaves the crate where
    // it was, nothing carrying it, a meter from the middle; 2: down 2 cm a tick from its 10th to its 34th, which the
    // crate falls after; 3: turned a degree a tick from its 10th to its 19th, which tilts the crate with it. Its twin
    // that UnityOnlyPhysics keeps Unity's does the same in plain C# (Lifting2D).
    public class Lifter2D : SimulatedIdentity
    {
        public int kind;
        public int ticks;

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            if (kind == 0 && ticks >= 10 && ticks < 60)
                transform.position += new Vector3(0, 0.02f, 0);
            if (kind == 1 && ticks >= 10 && ticks < 30)
                transform.position += new Vector3(0.05f, 0, 0);
            if (kind == 2 && ticks >= 10 && ticks < 35)
                transform.position += new Vector3(0, -0.02f, 0);
            if (kind == 3 && ticks >= 10 && ticks < 20)
                transform.rotation = Quaternion.Euler(0, 0, ticks - 9);
        }
    }
}
