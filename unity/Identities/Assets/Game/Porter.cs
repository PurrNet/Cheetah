using PurrNet.Cheetah;

namespace Identities
{
    // At the top of the Office scene, kept in `Awake` with no static to say there is one
    public class Porter : SimulatedIdentity
    {
        public int ticks;

        void Awake() => DontDestroyOnLoad(gameObject);

        [Simulate]
        void Count() => ticks++;
    }
}
