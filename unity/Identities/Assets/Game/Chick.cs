using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // The root of the Chick prefab, which a Hatchery makes (Hatchery.cs). A scene's own chick is number 0.
    public class Chick : SimulatedIdentity
    {
        public int number;
        public int age;
        public int pecked;                  // By its own beak, which names it as its prefab's root (Beak.cs)
        public Wards wards = Wards.Fire;    // One member in the prefab; a scene's chick has two set over it

        [Simulate]
        void Grow()
        {
            age += 1;
        }
    }
}
