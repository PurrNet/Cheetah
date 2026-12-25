using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Stops another object's coroutines (the Stops scene; StopsTests.cs plays it): the lantern's `Flicker`, which it
    // started by its name, by that name in the fifth tick, and everything of the lantern's in the tenth. A stop of
    // another object's coroutines keeps this method on one thread (unity/dev.purrnet.cheetah/Documentation~/coroutines.md).
    public class Snuffer : SimulatedIdentity
    {
        public Lantern lantern;
        public int ticks;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 5) lantern.StopCoroutine("Flicker");
            if (ticks == 10) lantern.StopAllCoroutines();
        }
    }
}
