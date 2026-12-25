using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // Unity's clock as the match's: a handler of `Spawned` that is a coroutine, a coroutine started and stopped, Invoke and
    // InvokeRepeating. Each stage stamps the tick it ran in (`ticks`, which Update counts), so a test reads when each
    // happened from the match's packet. The game runs sixty ticks a second.
    public class Timer : SimulatedIdentity
    {
        public int ticks;
        public float wait = 0.2f;
        public bool ready;

        // The OnSpawned coroutine: the tick it began in, and the tick it went on in after each wait
        public int started = -1, afterSeconds = -1, afterNull = -1, afterUntil = -1;

        // Invoke and InvokeRepeating, asked for in OnEarlySpawned
        public int rang = -1, firstChime = -1, chimes;

        // A coroutine started by Update, kept, and stopped; and one left to end
        public int counted, stoppedAt = -1, blinks, blinkedAt = -1;
        public bool blinking;
        Coroutine counting;

        // A loop over what is found that waits, in Unity's own spelling: the Healths there are in the forty-fifth
        // tick, one a tick; and how many a method Update calls counts in that tick
        public int found = -1, swept, sweptAt = -1;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned(Events.EarlySpawned e)
        {
            Invoke(nameof(Ring), 0.3f);
            InvokeRepeating(nameof(Chime), 0.2f, 0.5f);
        }

        [On<Events.Spawned>]
        IEnumerator OnSpawned(Events.Spawned e)
        {
            started = ticks;
            yield return new WaitForSeconds(wait);
            afterSeconds = ticks;
            yield return null;
            afterNull = ticks;
            yield return new WaitUntil(() => ready);
            afterUntil = ticks;
        }

        void Ring() => rang = ticks;

        void Chime()
        {
            if (firstChime < 0) firstChime = ticks;
            chimes += 1;
        }

        [Simulate] public void OnTick()
        {
            ticks += 1;
            if (ticks == 20) ready = true;
            if (ticks == 5)
            {
                counting = StartCoroutine(Count());
                StartCoroutine(Blink(3));
                // It ran until its first wait inside the call, as Unity's does
                blinking = blinks == 1;
            }
            if (ticks == 12 && counting != null)
            {
                StopCoroutine(counting);
                counting = null;
                stoppedAt = ticks;
            }
            if (ticks == 45)
            {
                found = Found();
                StartCoroutine(Sweep());
            }
        }

        // Unity's older spellings of the search, as a game written before has them: the simulation's search either way.
        // Unity says each is obsolete (the first from 6000.6 on), and they are what is tested
#pragma warning disable CS0618
        int Found()
        {
            int n = 0;
            foreach (var health in FindObjectsByType<Health>(FindObjectsSortMode.None)) n += 1;
            return n;
        }

        IEnumerator Sweep()
        {
            foreach (var health in FindObjectsOfType<Health>())
            {
                if (health != null) swept += 1;
                yield return null;
            }
            sweptAt = ticks;
        }
#pragma warning restore CS0618

        IEnumerator Count()
        {
            while (true)
            {
                counted += 1;
                yield return null;
            }
        }

        IEnumerator Blink(int times)
        {
            for (int i = 0; i < times; i++)
            {
                blinks += 1;
                yield return new WaitForSeconds(0.1f);
            }
            blinkedAt = ticks;
        }
    }
}
