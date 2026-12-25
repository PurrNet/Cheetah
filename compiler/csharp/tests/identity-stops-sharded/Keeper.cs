using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A sharded game keeps an object's tasks in the shard that owns it, and runs code in every shard that sees it: a stop by
// a count is what it has. A stop that ends tasks (another object's, and one of coroutines that wait for one another) is
// refused there, with the count to write. The coroutines are started by their names, which a stop by a name ends.
[assembly: Settings(title = "Sharded stops", shards = true)]

public class Keeper : SimulatedIdentity
{
    public Keeper other;
    public int age;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(nameof(Flash)); // expect: PCS0915
            StartCoroutine(nameof(Outer)); // expect: PCS0915
        }
        // Its own, by the count: as in any game
        if (age == 2) StopCoroutine(nameof(Flash));
        // Waits for another: by its tasks
        if (age == 3) StopCoroutine(nameof(Outer)); // expect: PCS0508
        // Another object's: by its tasks
        if (age == 4) other.StopAllCoroutines(); // expect: PCS0508
        if (age == 5) other.StopCoroutine(nameof(Flash)); // expect: PCS0508
    }

    IEnumerator Flash()
    {
        while (true) yield return null;
    }

    IEnumerator Outer()
    {
        yield return Inner();
        // Waits as it did: no handle of a match task is kept in a sharded game
        yield return StartCoroutine(Inner());
    }

    IEnumerator Inner()
    {
        yield return new WaitForSeconds(0.5f);
    }
}
