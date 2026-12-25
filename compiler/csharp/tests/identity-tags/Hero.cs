using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Hero : SimulatedIdentity
{
    public int id = 7;
    public int age;
    public int clearAt;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        gameObject.tag = "Player";
        StartCoroutine(Watch());
    }

    // A tag the code asks about and never gives: the build gives it to the objects Unity has under it, and here,
    // where no build does, no object has it. Its component is one as any other; a tag code gives is kept in the row
    [Simulate] public void OnTick()
    {
        age++;
        if (CompareTag("Boss")) age += 100;
    }

    // A search in a coroutine: each time it goes on it asks again, and finds what has the tag then
    IEnumerator Watch()
    {
        yield return null;
        while (GameObject.FindWithTag("Enemy") != null)
            yield return null;
        clearAt = age;
    }
}
