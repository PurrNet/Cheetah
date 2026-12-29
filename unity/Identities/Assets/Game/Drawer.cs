using PurrNet.Cheetah;

namespace Identities
{
    // Under a Trunk: it goes where the Trunk goes (Trunk.cs)
    public class Drawer : SimulatedIdentity
    {
        public int ticks;
        public int number;

        [Simulate]
        void Count() => ticks++;
    }
}
