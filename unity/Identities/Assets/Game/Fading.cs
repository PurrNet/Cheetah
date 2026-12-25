using PurrNet.Cheetah;

namespace Identities
{
    // What a Stray names (Stray.cs): an object that destroys itself a while after the match starts, as an Ember does,
    // and counts what was done to it until then.
    public class Fading : SimulatedIdentity
    {
        public float seconds = 0.5f;
        public int hits = 3;

        [On<Events.Spawned>]
        void OnSpawned(Events.Spawned e) => Destroy(gameObject, seconds);
    }
}
