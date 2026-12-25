using System.Collections;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

// A loop over `FindAll<T>()` in a coroutine, and one that waits.
// A loop that waits goes over the foes as they were when it started,
// as Unity's loop over the array `FindObjectsOfType<Foe>()` handed it does: one destroyed since is `null`, one made
// since is not in it.
public class Sweeper : SimulatedIdentity
{
    public int age, swept, gone, sweptAt;
    public int weakHit, weakAt;
    public int order, orderAt;
    public int counted, total;
    public int helped;
    public bool strong;
    public List<int> kept = new List<int> { 2, 5, 1 };
    public int bias = 1, rising, risingAt, firsts, sortedAt;
    public Scout scout;
    public int told;

    [Simulate] public void OnTick()
    {
        age += 1;
        // Another object's methods that loop: one that reads it, and one that changes it
        if (age == 3)
        {
            told = scout.Told(); // expect: PCS0902 PCS0938
            scout.Mark();
        }
        if (age == 1)
        {
            StartCoroutine(Sweep()); // expect: PCS0915
            StartCoroutine(Weak()); // expect: PCS0915
            StartCoroutine(Ranked()); // expect: PCS0915
            StartCoroutine(Sorts()); // expect: PCS0915
        }
        // Made while the loops wait: none of them goes over it
        if (age == 2) Spawn(new Foe { rank = 9 });
        if (age == 3) StartCoroutine(Tally()); // expect: PCS0915
        helped = Count(1);
        strong = AnyAbove(8);
    }

    // One foe a tick. The third destroyed itself in the first tick: it is `null` when the loop comes to it
    IEnumerator Sweep()
    {
        foreach (var foe in FindAll<Foe>()) // expect: PCS0917
        {
            if (foe == null)
            {
                gone += 1;
                continue;
            }
            foe.hp -= 1;
            swept += 1;
            yield return null;
        }
        sweptAt = age;
    }

    // A chain's loop: each foe is tested when the loop comes to it, as LINQ tests it
    IEnumerator Weak()
    {
        foreach (var foe in FindAll<Foe>().Where(f => f != null && f.rank >= 2)) // expect: PCS0917
        {
            foe.struck += 1;
            weakHit += 1;
            yield return null;
        }
        weakAt = age;
    }

    // A sorted chain is a list as its loop starts, in Unity too: here from a method the coroutine calls, which hands
    // the list back, and in Sorts below written in the coroutine
    IEnumerator Ranked()
    {
        foreach (var foe in ByRank())
        {
            if (foe == null) continue;
            order = order * 10 + foe.rank;
            yield return null;
        }
        orderAt = age;
    }

    List<Foe> ByRank() => FindAll<Foe>().OrderByDescending(f => f.rank).ToList(); // expect: PCS0916

    // A coroutine sorts as any method does: a chain a loop that waits goes
    // over, made as the loop starts, before the first wait; and after one a list of the object's, by itself and by a
    // comparison that reads the object's field, a list of the coroutine's own, and a chain made into a list
    IEnumerator Sorts()
    {
        foreach (var foe in FindAll<Foe>().OrderBy(f => f.rank)) // expect: PCS0916
        {
            if (foe == null) continue;
            rising = rising * 10 + foe.rank;
            yield return null;
        }
        risingAt = age;
        kept.Sort();
        firsts = kept[0];
        yield return null;
        kept.Sort((a, b) => (b * bias).CompareTo(a * bias));
        var mine = new List<int> { 3, 1, 2 };
        mine.Sort();
        var sorted = kept.OrderBy(k => k).ToList(); // expect: PCS0916
        firsts = firsts * 1000 + kept[0] * 100 + mine[0] * 10 + sorted[2];
        sortedAt = age;
    }

    // A loop that doesn't wait reads the rows where they are, in a coroutine as anywhere
    IEnumerator Tally()
    {
        foreach (var foe in FindAll<Foe>())
        {
            counted += 1;
            total += foe.rank;
        }
        yield return null;
        total += 100;
    }

    // ...and so does a method other code calls, and a chain in one
    int Count(int above)
    {
        int n = 0;
        foreach (var foe in FindAll<Foe>())
            if (foe.rank > above) n += 1;
        return n;
    }

    bool AnyAbove(int rank) => FindAll<Foe>().Any(f => f.rank > rank);
}
