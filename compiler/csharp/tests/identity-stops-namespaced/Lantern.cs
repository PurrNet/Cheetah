// Stops that write helpers, in a namespace, as a Unity project's classes are: a helper is written after the
// namespaces, so it names the class and its coroutines with theirs. The lantern starts `Flicker` by its name and by its
// call, `Glow` by its call, and asks for `Ring` and `Chime` later; it asks whether a call waits, cancels the ring, and
// stops all of its own. The snuffer, of another namespace, asks and stops the lantern's.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

namespace Lights
{
    public class Lantern : SimulatedIdentity
    {
        public int ticks, flickers, glows, rings, chimes;
        public bool waiting;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 1)
            {
                StartCoroutine(nameof(Flicker)); // expect: PCS0915
                StartCoroutine(Flicker()); // expect: PCS0915
                StartCoroutine(Glow()); // expect: PCS0915
                Invoke(nameof(Ring), 1f);
                Invoke(nameof(Chime), 1f);
            }
            waiting = IsInvoking();
            if (ticks == 3) CancelInvoke(nameof(Ring));
            if (ticks == 8) StopAllCoroutines();
        }

        void Ring() => rings += 1;

        void Chime() => chimes += 1;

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
