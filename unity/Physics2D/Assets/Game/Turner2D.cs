using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A one-way platform of the Turned2D scene (Assets/Editor/TurnedSetup2D.cs)
    // that its own code turns to let through from above at its 100th tick, under a crate that has long rested on it,
    // beside its twin of Unity's own (UnityTurner2D). The test holds the two crates to falling through alike.
    public class Turner2D : SimulatedIdentity
    {
        public int ticks;

        [Simulate]
        void OnTick()
        {
            ticks += 1;
            if (ticks == 100) GetComponent<PlatformEffector2D>().rotationalOffset = 180;
        }
    }
}
