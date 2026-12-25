using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Watcher : SimulatedIdentity
{
    public Body first, second; // The second is an Armored
    public Siren siren;
    public int age, read, picked, kept, bled, waited, waitedBoth, faded, counted;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        siren.Rang += Fade; // expect: PCS0938
        siren.Rang += Count;
        siren.then = Fade;
    }

    [Simulate]
    void Watches()
    {
        age += 1;
        if (age == 1)
        {
            // What a method gives, worked out once, then asked of and read
            read = first.Next()?.hp ?? -1; // expect: PCS0902 PCS0938
            var found = second.Next() ?? first; // expect: PCS0938
            if (found == first) picked += 1;
            second.Next()?.Take(9);
            first.Next()?.Take(8);
            // One with a type parameter
            if (first.Keep(second) == second) kept += 1;
            // One that starts a coroutine, in the middle of a line
            bled = first.Bleed() * 100 + second.Bleed();
            // Through an interface, one that changes the object it is handed
            IHurt hurt = second;
            hurt.Hurt(1, first); // expect: PCS0938
        }
        if (age == 4) StartCoroutine(Waiting()); // expect: PCS0915
        if (age == 10) siren.Ring(); // expect: PCS0938
    }

    // Waits for another object's coroutines: one run in this one, and one that is that object's own
    IEnumerator Waiting()
    {
        yield return first.Burn(); // expect: PCS0938
        waited = age;
        yield return second.StartCoroutine(second.Burn()); // expect: PCS0938
        waitedBoth = age;
    }

    void Fade() => StartCoroutine(Fading());

    IEnumerator Fading()
    {
        yield return null;
        faded += 1;
    }

    void Count()
    {
        foreach (var body in FindAll<Body>()) counted += body.hp;
    }
}
