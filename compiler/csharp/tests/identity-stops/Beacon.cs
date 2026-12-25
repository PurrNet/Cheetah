using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// One coroutine started by its call and twice by its name, then stopped by its name: Unity's stop ends the two started
// by the name and none other (its own run pins it: UnityStopsTests). A count can't tell them apart, so the starts by
// the name go through a function of their own (`Beacon_PulseByName`), whose tasks the stop ends.
public class Beacon : SimulatedIdentity
{
    public int age, pulses;

    IEnumerator Pulse()
    {
        while (true)
        {
            pulses += 1;
            yield return null;
        }
    }

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(Pulse());
            StartCoroutine(nameof(Pulse));
            StartCoroutine(nameof(Pulse));
        }
        if (age == 3) StopCoroutine(nameof(Pulse)); // expect: PCS0915
    }
}
