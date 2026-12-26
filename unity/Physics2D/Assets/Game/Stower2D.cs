using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Turns off and on the children of a cart that are part of its body, through plain GameObject fields
    // (Assets/Editor/ActivePartsSetup2D.cs): the lid off on its 60th tick, and on again on its 140th, as the shelf, which
    // has the pin's collider under it, goes off
    public class Stower2D : SimulatedIdentity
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
