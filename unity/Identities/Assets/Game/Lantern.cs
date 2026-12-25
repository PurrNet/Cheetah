using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Coroutines another object stops (the Stops scene, made by Assets/Editor/StopsSetup.cs; StopsTests.cs plays it,
    // and the Snuffer stops them). In its first tick the lantern starts `Flicker` by its name and `Glow` by its call;
    // each counts once inside the call and once a tick after, until it is stopped.
    public partial class Lantern : SimulatedIdentity
    {
        public int ticks, flickers, glows, spawned;

        [On<Events.Spawned>]
        void OnSpawned()
        {
            spawned += 1;
            View(() => Seen.lanternViewSpawned++);
        }

        [On<Events.Spawned>, Local]
        void OnLocalSpawned() => Seen.lanternLocalSpawned++;

        [On<Events.Spawned>, Local, Verified]
        void OnVerifiedSpawned() => Seen.lanternVerifiedSpawned++;

        [On<Events.Shown>, Local]
        void OnLocalShown() => Seen.lanternLocalShown++;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 1)
            {
                StartCoroutine(nameof(Flicker));
                StartCoroutine(Glow());
            }
        }

        IEnumerator Flicker()
        {
            while (true)
            {
                flickers += 1;
                yield return null;
            }
        }

        IEnumerator Glow()
        {
            while (true)
            {
                glows += 1;
                yield return null;
            }
        }
    }
}
