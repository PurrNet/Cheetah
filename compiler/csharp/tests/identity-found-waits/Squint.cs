using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine whose first statement is no wait purrc is sure of: the call that starts it hands it its query, as
// before, and the method that starts it reads the foes (Lookout.cs has those that wait first). A wait of a number
// worked out while the game runs, and a statement before the wait.
public class Squint : SimulatedIdentity
{
    public float pause = 0.2f;
    public int age, peered, counted;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(Peer()); // expect: PCS0915
            StartCoroutine(Count()); // expect: PCS0915
        }
    }

    IEnumerator Peer()
    {
        yield return new WaitForSeconds(pause);
        foreach (var foe in FindAll<Foe>())
            peered += foe.rank;
    }

    IEnumerator Count()
    {
        int n = 0;
        yield return null;
        foreach (var foe in FindAll<Foe>())
            n += 1;
        counted = n;
    }
}
