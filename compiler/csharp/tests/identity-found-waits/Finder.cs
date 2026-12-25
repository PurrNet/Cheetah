using System.Collections;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's own spelling of every one of an identity, `FindObjectsOfType<Foe>()` and `FindObjectsByType<Foe>(...)`, is
// `FindAll<Foe>()`: a loop reads the foes where they are and makes no array, a chain from it is one loop, and a loop
// that waits keeps the foes it started with, as Unity's goes over the array it was handed. The simulation has no
// object that is off, so the forms that take those in, or leave them out, find the same foes. Every form Unity has
// had is here once: with a sort mode (until 6000.6) and without (since).
public class Finder : SimulatedIdentity
{
    public int age, total, looked, strong, count, above, ends, listed;
    public bool nine;
    public int swept, gone, sweptAt;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        StartCoroutine(Sweep());
    }

    // (Each search in a method the simulation runs for every Finder every tick says what it costs, PCS0933: step 3b's
    // hint, which a chain from the search has too.)
    [Simulate] public void OnTick()
    {
        age += 1;
        total = 0;
        foreach (var foe in FindObjectsOfType<Foe>()) total += foe.rank; // expect: PCS0933
        // A loop that changes what it finds, with the type said
        foreach (Foe foe in FindObjectsByType<Foe>(FindObjectsSortMode.None)) // expect: PCS0933
        {
            foe.seen += 1;
            looked += 1;
        }
        strong = FindObjectsByType<Foe>().Count(f => f.rank > 2); // expect: PCS0933
        count = FindObjectsOfType<Foe>(true).Count(); // expect: PCS0933
        nine = FindObjectsByType<Foe>(FindObjectsInactive.Include, FindObjectsSortMode.InstanceID).Any(f => f.rank == 9); // expect: PCS0933
        above = Above(1);
        // The array, where the code asks for one: a list made here. (The second hint is of the loop above, which
        // changes foes: what the list's foes are read for has to see those changes.)
        var ranked = FindObjectsOfType<Foe>().OrderByDescending(f => f.rank).ToArray(); // expect: PCS0916 PCS0902 PCS0933
        ends = ranked.Length > 0 ? ranked[ranked.Length - 1].rank * 10 + ranked[0].rank : 0; // expect: PCS0902
        listed = 0;
        foreach (var foe in FindObjectsByType<Foe>(FindObjectsInactive.Exclude).ToList()) listed += foe.rank; // expect: PCS0916 PCS0902 PCS0933
    }

    // A method other code calls, with the class said as Unity's code often does
    int Above(int rank)
    {
        int n = 0;
        foreach (var foe in Object.FindObjectsOfType<Foe>())
            if (foe.rank > rank) n += 1;
        return n;
    }

    // `foreach (var e in FindObjectsOfType<Enemy>()) { ...; yield return null; }`
    IEnumerator Sweep()
    {
        foreach (var foe in FindObjectsOfType<Foe>()) // expect: PCS0917
        {
            if (foe == null)
            {
                gone += 1;
                continue;
            }
            foe.seen += 100;
            swept += 1;
            yield return null;
        }
        sweptAt = age;
    }
}
