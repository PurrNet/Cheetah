using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Calls a method that starts a coroutine on each object it finds: each one's coroutine is its own. And starts one of
// its own that it hands each: that one is the sweeper's, and reaches the object it is handed.
public class Sweeper : SimulatedIdentity
{
    public int age, drained;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 9)
            foreach (var found in FindAll<Target>())
            {
                found.Hit();
                StartCoroutine(Drain(found)); // expect: PCS0915
            }
    }

    // Handed another object: the parameter is a reference to it, read and changed after each wait
    IEnumerator Drain(Target from)
    {
        yield return null;
        from.hp -= 10; // expect: PCS0938
        drained = from.hp;
    }
}
