using PurrNet.Cheetah;

namespace Identities
{
    // A prefab whose root is simulated too, with a Doorman under it: placed in the Office scene, and made by the Bursar
    public class Foyer : SimulatedIdentity
    {
        public int ticks;

        [Simulate]
        void Count() => ticks++;
    }
}
