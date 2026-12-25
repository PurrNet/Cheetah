using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Subscribes to the Bell's `Rang` in the simulation's code (Bell.cs; the Bells scene): the subscription is the
    // match's, and each ring calls `Heard` for this object inside the tick, on every machine, its fields the match's.
    public class Ringer : SimulatedIdentity
    {
        public Bell bell;
        public int heard;
        public int last;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned(Events.EarlySpawned e)
        {
            bell.Rang += Heard;
        }

        void Heard(int count)
        {
            heard++;
            last = count;
        }
    }
}
