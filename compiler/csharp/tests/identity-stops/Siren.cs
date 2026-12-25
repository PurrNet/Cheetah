using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine started by its call and never stopped: the class has no count of its stops. (A stop by its name,
// `StopCoroutine(nameof(Wail))`, would end nothing, in Unity as here, and is refused: identity-errors, Stops.cs.)
public class Siren : SimulatedIdentity
{
    public int age, wails;

    IEnumerator Wail()
    {
        while (true)
        {
            wails += 1;
            yield return null;
        }
    }

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1) StartCoroutine(Wail()); // expect: PCS0915
    }
}
