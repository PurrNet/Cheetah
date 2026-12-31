using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Stands in a Cart, a GameObject with no script, and after a second lifts it a meter with all that's in it
    // (ShelvesTests.cs)
    public class Lifter : SimulatedIdentity
    {
        public Transform cart;
        public int ticks;
        public Vector3 at;

        [Simulate] public void OnTick()
        {
            ticks++;
            if (ticks == 30) cart.position += Vector3.up;
            at = transform.position;
        }
    }
}
