// A prefab the Inspector decides, played in Unity:
// `shot` is a GameObject, and what Instantiate makes of it is asked nothing but Unity's Destroy after a
// time, so the line is written both ways. The Either scene (Assets/Editor/EitherSetup.cs) has two Muzzles: the Gun,
// whose `shot` is the Slug prefab, a simulated class, which the line spawns as an entity of the match; and the Barrel,
// whose `shot` is the Puff prefab, particles alone, which the line makes on each machine as a shown line, and no
// entity. Each does what Unity does with what its field holds (Assets/Tests/Play/EitherTests.cs).

using PurrNet.Cheetah;
using UnityEngine;

namespace Either
{
    public partial class Muzzle : SimulatedIdentity
    {
        public GameObject shot;
        public int every = 15; // The ticks between shots
        public int ticks, fired;

        [Simulate]
        void Fire()
        {
            ticks += 1;
            if (ticks % every != 0)
                return;
            if (shot == null)
                return;
            fired += 1;
            var made = Instantiate(shot, transform.position, transform.rotation);
            Destroy(made, 1f);
        }
    }
}
