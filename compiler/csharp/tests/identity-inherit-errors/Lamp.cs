using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Stops across a class and the class under it (Torch.cs): an object's coroutines are those of every class it is, each
// kept in its own class's part of the object. A stop by a name in the class that declares the coroutine is built where
// it is a count; one that ends tasks there, and one that reaches another class's coroutines, aren't yet, and say what
// to write.
public class Lamp : SimulatedIdentity
{
    public int age, glows, flickers;

    protected IEnumerator Glow()
    {
        while (true)
        {
            glows += 1;
            yield return null;
        }
    }

    IEnumerator Flicker()
    {
        while (true)
        {
            flickers += 1;
            yield return null;
        }
    }

    protected virtual IEnumerator Fade()
    {
        yield return null;
        glows -= 1;
    }

    [Simulate]
    protected virtual void Update()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(nameof(Glow)); // expect: PCS0915
            StartCoroutine(nameof(Flicker)); // expect: PCS0915
            StartCoroutine(Flicker()); // expect: PCS0915
            // Torch overrides it: which one runs is the entity's, and a name starts one of its class
            StartCoroutine(nameof(Fade)); // expect: PCS0508
        }
        if (age == 3) StopGlow();
        // Started both ways, so its stop by the name ends tasks, which a class with classes under it can't yet
        if (age == 4) StopCoroutine(nameof(Flicker)); // expect: PCS0508
        // Torch, under it, has a coroutine of its own
        if (age == 5) StopAllCoroutines(); // expect: PCS0508
    }

    // By its name in the class that declares it, by its count: built, and a class under it calls it
    protected void StopGlow() => StopCoroutine(nameof(Glow));
}
