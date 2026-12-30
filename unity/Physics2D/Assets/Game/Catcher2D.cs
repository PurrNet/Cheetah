using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A ball under a rope that is off in the Inspector, which its code turns on as it falls, on its 5th tick, as its twin
    // UnityCatcher2D does Unity's (Assets/Editor/SwitchesSetup2D.cs)
    public class Catcher2D : SimulatedIdentity
    {
        public int ticks;
        public bool wasOff, caught;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 1) wasOff = !GetComponent<PurrDistanceJoint2D>().enabled;
            if (ticks == 5) GetComponent<PurrDistanceJoint2D>().enabled = true;
            caught = GetComponent<PurrDistanceJoint2D>().enabled;
        }
    }
}
