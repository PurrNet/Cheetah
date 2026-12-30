// A list handed to a coroutine, or to an `async PurrTask` method, is one list in C#, and in the simulation a copy the
// waiting code keeps from when it starts: refused where the code can tell the two apart, with what to write instead.

using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public struct Wave
{
    public int size;
    public List<int> ids;
}

public class Turret : SimulatedIdentity
{
    public List<int> targets = new List<int>();
    public List<int> path = new List<int>();
    public List<int> road = new List<int>();
    public int[] ammo = new int[4];
    public int[] times = new int[4];
    public Dictionary<int, int> marks = new Dictionary<int, int>();
    public Wave wave;
    public int fired;

    [Simulate]
    void Changes()
    {
        targets.Remove(3);
        ammo[0] -= 1;
        marks[1] = 2;
        wave.ids.Add(1);
        road = new List<int>();
    }

    // Read after a wait
    [Simulate]
    void Started()
    {
        StartCoroutine(Volley(targets)); // expect: PCS0402 PCS0915
        StartCoroutine(Emptied(ammo)); // expect: PCS0402 PCS0915
        StartCoroutine(EachShot(ammo)); // expect: PCS0402 PCS0915
        StartCoroutine(Marked(marks)); // expect: PCS0402 PCS0915
        StartCoroutine(Waved(wave)); // expect: PCS0401 PCS0915
        StartCoroutine(Named(targets)); // expect: PCS0402 PCS0915
        StartCoroutine(After(targets)); // expect: PCS0402 PCS0915
        Later(targets); // expect: PCS0402
        StartCoroutine(nameof(Volley), targets); // expect: PCS0402 PCS0915
        Fire(targets); // expect: PCS0402
    }

    IEnumerator Volley(List<int> at)
    {
        for (int i = 0; i < at.Count; i++)
        {
            fired += at[i];
            yield return new WaitForSeconds(0.2f);
        }
    }

    IEnumerator Emptied(int[] left)
    {
        yield return null;
        fired += left[0];
    }

    IEnumerator EachShot(int[] left)
    {
        foreach (int n in left)
        {
            fired += n;
            yield return null;
        }
    }

    IEnumerator Marked(Dictionary<int, int> by)
    {
        yield return new WaitWhile(() => fired < 3);
        fired += by.Count;
    }

    IEnumerator Waved(Wave of)
    {
        yield return null;
        fired += of.ids.Count;
    }

    IEnumerator Named(List<int> at)
    {
        var all = at;
        yield return null;
        fired += all.Count;
    }

    IEnumerator After(List<int> at)
    {
        yield return Volley(at);
    }

    async PurrTask Later(List<int> at)
    {
        await Wait.Ticks(3);
        fired += at.Count;
    }

    void Fire(List<int> at) => StartCoroutine(Volley(at)); // expect: PCS0915

    // Changed by the coroutine
    [Simulate]
    void Taken()
    {
        StartCoroutine(Empty(path)); // expect: PCS0402 PCS0915
        var mine = new List<int> { 1, 2 };
        StartCoroutine(Empty(mine)); // expect: PCS0402 PCS0915
        fired += mine.Count;
        var other = new List<int> { 1, 2 };
        StartCoroutine(Volley(other)); // expect: PCS0402 PCS0915
        other.Add(3);
    }

    IEnumerator Empty(List<int> all)
    {
        while (all.Count > 0)
        {
            all.RemoveAt(0);
            yield return null;
        }
    }

    // Not refused: nothing changes what is handed, or only before it, it is a copy by its own words, or it is read before
    // the first wait
    [Simulate]
    void Fine()
    {
        StartCoroutine(Emptied(times)); // expect: PCS0915
        StartCoroutine(Volley(road)); // expect: PCS0915
        StartCoroutine(Volley(new List<int>(targets))); // expect: PCS0915
        StartCoroutine(Counted(targets)); // expect: PCS0915
        StartCoroutine(Own(targets)); // expect: PCS0915
        var picked = new List<int>();
        foreach (int id in targets)
            if (id > 2) picked.Add(id);
        StartCoroutine(Volley(picked)); // expect: PCS0915
        var gone = new List<int> { 1 };
        StartCoroutine(Empty(gone)); // expect: PCS0915
    }

    // Waited for: a local is read again only once it is over
    IEnumerator Both()
    {
        var some = new List<int> { 1 };
        yield return Volley(some);
        some.Add(2);
        yield return Volley(some);
    }

    IEnumerator Counted(List<int> at)
    {
        int count = at.Count;
        yield return null;
        fired += count;
    }

    IEnumerator Own(List<int> at)
    {
        var rest = new List<int>(at);
        while (rest.Count > 0)
        {
            rest.RemoveAt(0);
            yield return null;
        }
    }
}
