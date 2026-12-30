using PurrNet.Cheetah;

namespace Identities
{
    // In the Office scene (made by Assets/Editor/OfficeSetup.cs; OfficeTests.cs plays it), under the plain root of the Core
    // prefab, which holds the managers: it comes out from under it and keeps itself across scene loads, in simulated code
    public class Steward : SimulatedIdentity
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
