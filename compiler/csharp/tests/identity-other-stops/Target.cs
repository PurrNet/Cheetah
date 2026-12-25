using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// What another object stops and cancels of this one's: its coroutines (one started by its name, and one handed nothing
// of this class's, started by its call), its [On<T>] coroutine, its later calls. And one target stops all of its own, by
// the counts, in the same tick.
public class Target : SimulatedIdentity
{
    public int mode, age, flashes, started, rings, chimes;

    // Unity's coroutine Start: counts every tick until it is stopped
    [On<Events.Spawned>]
    IEnumerator OnSpawned(Events.Spawned e)
    {
        while (true)
        {
            started += 1;
            yield return null;
        }
    }

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            Invoke(nameof(Ring), 0.5f);
            InvokeRepeating(nameof(Chime), 0.1f, 0.2f);
            StartCoroutine(nameof(Flash)); // expect: PCS0915
        }
        if (mode == 9 && age == 3) StopAllCoroutines();
    }

    void Ring() => rings += 1;

    void Chime() => chimes += 1;

    IEnumerator Flash()
    {
        while (true)
        {
            flashes += 1;
            yield return null;
        }
    }

    // A method another object calls, which starts this object's coroutine
    public void Poke(Striker by)
    {
        StartCoroutine(Ping(by));
    }

    // Handed nothing of this class's: the striker it counts on is its parameter. It is this object's all the same,
    // which this object's `StopAllCoroutines` finds; started by its call, no stop by its name finds it (Unity's either).
    IEnumerator Ping(Striker by)
    {
        while (true)
        {
            yield return null;
            by.pings += 1; // expect: PCS0938
        }
    }
}
