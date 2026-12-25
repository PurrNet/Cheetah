using PurrNet.Cheetah;
using UnityEngine;

namespace Shown
{
    // A spawn's effect, as a Unity developer writes one: `Awake` plays the prefab's sound. Marked, `Awake` is the
    // simulation's, run as the spawn is applied at the end of its tick, and Unity calls none; its View of Unity's
    // AudioSource and plain C# is played once, on the GameObject made for the entity in the frame that shows that
    // tick (the Spark prefab, which a Flood makes one of when told to: Spawning.purr).
    public partial class Spark : SimulatedIdentity
    {
        public int power;
        public AudioSource pop;
        public Dial dial;

        [On<Events.EarlySpawned>]
        void Awake()
        {
            power += 1;
            View(() =>
            {
                pop.Play();
                dial.Woke(power);
            });
        }
    }
}
