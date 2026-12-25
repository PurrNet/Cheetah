using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine whose first statement is a wait goes through what it finds only once it has waited, so the call that
// starts it hands it no query and the method that starts it reads nothing of the foes for its sake:
// purrc says "starts Lookout_Look: it goes through its query only once
// it has waited", and `Lookout_Update` waits for none of the methods that change the foes.
public class Lookout : SimulatedIdentity
{
    public int age, seen, seenAt, glanced;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 4)
        {
            StartCoroutine(Look()); // expect: PCS0915
            StartCoroutine(Glance()); // expect: PCS0915
        }
    }

    IEnumerator Look()
    {
        yield return null;
        foreach (var foe in FindAll<Foe>())
            seen += foe.rank;
        seenAt = age;
    }

    IEnumerator Glance()
    {
        yield return new WaitForFixedUpdate();
        glanced = FindObjectsOfType<Foe>().Length;
    }
}
