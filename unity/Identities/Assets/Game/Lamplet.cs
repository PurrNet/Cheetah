using PurrNet.Cheetah;

namespace Identities
{
    // Lies on a plain object of the Attic scene till a Trunk takes it (Trunk.cs). Nothing of its own class keeps it or moves it
    public class Lamplet : SimulatedIdentity
    {
        public int ticks;

        [Simulate]
        void Count() => ticks++;
    }
}
