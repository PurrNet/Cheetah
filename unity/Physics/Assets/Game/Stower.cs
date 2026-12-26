using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Turns off and on the children of a cart that are part of its body, through plain GameObject fields
    // (Assets/Editor/ActivePartsSetup.cs): the lid off on its 60th tick, and on again on its 140th, as the shelf, which
    // has the pin's collider under it, goes off
    public class Stower : SimulatedIdentity
    {
        public GameObject lid;
        public GameObject shelf;
        public int ticks;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 60) lid.SetActive(false);
            if (ticks == 140)
            {
                lid.SetActive(true);
                shelf.SetActive(false);
            }
        }
    }
}
