using PurrNet.Cheetah;
using UnityEngine;

// A search finds the objects that are off or doesn't by a value the code is compiled with: the query it goes through
// is made then (tests/identity-active has both kinds).
public class Off : SimulatedIdentity
{
    public bool includeOff;
    public int count;

    [Simulate]
    void Count()
    {
        count = FindObjectsOfType<Off>(includeOff).Length; // expect: PCS0538 PCS0933
        foreach (var each in FindObjectsByType<Off>(includeOff ? FindObjectsInactive.Include : FindObjectsInactive.Exclude, FindObjectsSortMode.None)) count += 1; // expect: PCS0538 PCS0933
    }
}
