using PurrNet.Cheetah;

namespace Identities
{
    // Under the Cargo in the Dock scene: it goes where the Cargo goes (Cargo.cs)
    public class CargoLid : SimulatedIdentity
    {
        public int ticks;

        [Simulate]
        void Count() => ticks++;
    }
}
