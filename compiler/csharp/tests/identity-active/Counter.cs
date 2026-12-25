using PurrNet.Cheetah;
using UnityEngine;

// Unity's searches leave the objects that are off out; the forms told to include them, and only those, find them.
public class Counter : SimulatedIdentity
{
    public int on, every, looped, included, first;

    [Simulate]
    void Update()
    {
        on = FindObjectsOfType<Blinker>().Length; // expect: PCS0933
        every = FindObjectsOfType<Blinker>(true).Length; // expect: PCS0933
        looped = 0;
        foreach (var blinker in FindAll<Blinker>()) looped += 1;
        included = 0;
        foreach (var blinker in FindObjectsByType<Blinker>(FindObjectsInactive.Include, FindObjectsSortMode.None)) included += 1; // expect: PCS0933
        first = FindFirstObjectByType<Blinker>() != null ? 1 : 0;
    }
}
