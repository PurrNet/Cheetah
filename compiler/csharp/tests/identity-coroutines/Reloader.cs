// Coroutines as Unity writes them: methods that change the object's own fields between waits, started with
// StartCoroutine, kept and stopped. Each is an async function handed the component, and StartCoroutine is its call.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

namespace Arena
{
    public class Reloader : SimulatedIdentity
    {
        public float reloadTime = 0.3f;
        public int age, ammo, reloads, startedAt, doneAt, counted, stoppedAt, afterKept, afterStarted;
        public int hits, hitsSeen, flashedAt;
        public bool reloading, flashing;
        Coroutine counting, reload;

        [Simulate] public void OnTick()
        {
            age += 1;
            if (age == 1)
            {
                StartCoroutine(Reload(3)); // expect: PCS0915
                // It ran until its first yield inside the call, as Unity's does
                startedAt = reloading ? age : -1;
                counting = StartCoroutine(Count()); // expect: PCS0915
            }
            if (age == 6 && counting != null)
            {
                StopCoroutine(counting);
                counting = null;
                stoppedAt = age;
            }
            if (age == 3)
            {
                Hurt();
                // The method ran to its end inside the call, and its coroutine until its first yield
                hitsSeen = flashing ? hits : -1;
            }
            if (age == 8) Arm();
            // Stopping one that ended, and one that never started, is no error
            if (age == 30)
            {
                StopCoroutine(reload);
                if (counting == null) StopCoroutine(counting);
            }
        }

        IEnumerator Reload(int rounds)
        {
            reloading = true;
            yield return new WaitForSeconds(reloadTime);
            ammo += rounds;
            reloads += 1;
            reloading = false;
            doneAt = age;
        }

        IEnumerator Count()
        {
            while (true)
            {
                counted += 1;
                yield return null;
            }
        }

        // A plain method that starts a coroutine, as Unity's code does everywhere: it is lowered to a plain function,
        // which starts the task, so its call is a call
        void Hurt()
        {
            StartCoroutine(Flash()); // expect: PCS0915
            hits += 1;
        }

        IEnumerator Flash()
        {
            flashing = true;
            yield return new WaitForSeconds(0.2f);
            flashing = false;
            flashedAt = age;
        }

        // A method that asks to be called later, called by the Update: it sends, and starts no task
        void Arm() => Invoke(nameof(Fire), 0.1f);

        // Called by the handler written for the Invoke, which runs for one entity at a time: no hint
        void Fire() => StartCoroutine(Chain());

        // One coroutine waits for another it started and kept, then for one it starts where it waits
        IEnumerator Chain()
        {
            reload = StartCoroutine(Reload(1));
            yield return reload;
            afterKept = age;
            Coroutine second = StartCoroutine(Reload(2));
            yield return second;
            yield return StartCoroutine(Reload(4));
            afterStarted = age;
        }
    }
}
