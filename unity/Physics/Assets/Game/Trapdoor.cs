using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Scenery of one BoxCollider with a crate resting on it, which turns its collider off from simulated code on its
    // fiftieth tick (`GetComponent<Collider>().enabled = false`): the
    // crate falls through it onto the floor. What its code reads of its collider each tick is kept
    public class Trapdoor : SimulatedIdentity
    {
        public int ticks;
        public bool shut;

        [Simulate]
        void Open()
        {
            ticks += 1;
            if (ticks == 50)
                GetComponent<Collider>().enabled = false;
            shut = GetComponent<Collider>().enabled;
        }
    }
}
