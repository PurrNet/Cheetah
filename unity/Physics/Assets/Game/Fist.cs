using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // On the hitbox a Hitter's clips turn on and off, which is off in the scene: how often it heard each, and what it hit
    public class Fist : SimulatedIdentity
    {
        public int swings, rests, hits;

        [On<Events.Enabled>] void OnEnabled() => swings += 1;
        [On<Events.Disabled>] void OnDisabled() => rests += 1;
        [On<Events.Touched>] void OnTriggerEnter(Collider other) => hits += 1;
    }
}
