using System.Collections;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's own searches (step 3b) at the start of a chain and across a coroutine's waits (step 3c)
public class Watch : SimulatedIdentity
{
    public int age, strong, walkers, tagged, registered, firstHp;
    public int swept, sweptGone, sweptAt, heard, heardGone, heardAt;
    public Walker first;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        StartCoroutine(Sweep());
        StartCoroutine(Hear());
    }

    // (Each search in a method the simulation runs for every Watch every tick says what it costs, PCS0933)
    [Simulate] public void OnTick()
    {
        age++;
        // A chain from the search is one loop over the walkers where they are
        strong = FindObjectsOfType<Walker>().Count(w => w.hp > 1); // expect: PCS0933
        walkers = FindObjectsOfType<Walker>().Length; // expect: PCS0933
        first = FindObjectOfType<Walker>();
        firstHp = first != null ? first.hp : -1;
        tagged = GameObject.FindGameObjectsWithTag("Enemy").Length; // expect: PCS0933
        registered = Walker.All.Count;
    }

    // A loop over a tag's objects that waits goes over those that had the tag as it started, kept in a list: of one
    // destroyed while it waits, the component asked for is `null` when the loop comes to it
    IEnumerator Sweep()
    {
        yield return new WaitForSeconds(0.2f);
        foreach (GameObject enemy in GameObject.FindGameObjectsWithTag("Enemy")) // expect: PCS0917
        {
            var walker = enemy.GetComponent<Walker>();
            if (walker == null)
            {
                sweptGone++;
                continue;
            }
            swept += walker.hp;
            yield return new WaitForSeconds(0.3f);
        }
        sweptAt = age;
    }

    // ...and so does a loop over a registry
    IEnumerator Hear()
    {
        foreach (var walker in Walker.All) // expect: PCS0917
        {
            if (walker == null)
            {
                heardGone++;
                continue;
            }
            heard += walker.hp;
            yield return new WaitForSeconds(0.3f);
        }
        heardAt = age;
    }
}
