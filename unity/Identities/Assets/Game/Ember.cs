using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Destroys its object a while after the match starts: `Destroy(gameObject, seconds)` is the match's clock, so the
    // entity goes in the same tick on every machine, and the object that shows it is put to sleep then.
    public class Ember : SimulatedIdentity
    {
        public float seconds = 0.5f;
        public int age;

        [On<Events.Spawned>]
        void OnSpawned(Events.Spawned e) => Destroy(gameObject, seconds);

        [Simulate]
        void Burn() => age += 1;
    }
}
