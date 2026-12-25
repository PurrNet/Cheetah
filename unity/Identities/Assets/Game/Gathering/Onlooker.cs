using PurrNet.Cheetah;

namespace Identities
{
    // One with a one-line [View] that reads one field
    public class Onlooker : SimulatedIdentity
    {
        public int number;
        public float health = 100;
        [Local] public float seen; // This machine's

        [View] void Look() => seen = health;
    }
}
