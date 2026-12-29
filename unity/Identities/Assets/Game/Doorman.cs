using PurrNet.Cheetah;

namespace Identities
{
    // Under a Foyer in its file, and out from under it as it is made: it stays when the Foyer goes
    public class Doorman : SimulatedIdentity
    {
        public int ticks;

        [On<Events.EarlySpawned>]
        void Settle(Events.EarlySpawned spawned)
        {
            transform.SetParent(null);
            DontDestroyOnLoad(gameObject);
        }

        [Simulate]
        void Count() => ticks++;
    }
}
