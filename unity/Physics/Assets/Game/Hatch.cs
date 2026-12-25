using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Scenery of one BoxCollider that's off in the Inspector, which purr bakes into the simulation off because this
    // class turns it on: on its tenth tick (`GetComponent<BoxCollider>().enabled = true`), before the ball dropped over
    // it gets there, so the ball lands on it
    public class Hatch : SimulatedIdentity
    {
        public int ticks;

        [Simulate]
        void Close()
        {
            ticks += 1;
            if (ticks == 10)
                GetComponent<BoxCollider>().enabled = true;
        }
    }
}
