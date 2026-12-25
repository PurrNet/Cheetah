using PurrNet.Cheetah;
using UnityEngine;

// Starts coroutines on the objects it names, in the ticks its age says, and keeps one to stop it.
public class Striker : SimulatedIdentity
{
    public Target target, spare;
    public int age, flashesSeen, seen;
    Coroutine routine;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            target.watcher = this; // expect: PCS0938
            spare.watcher = this; // expect: PCS0938
            target.TakeDamage(3);
            // Unity runs a started coroutine to its first `yield` inside the call: so does the simulation
            flashesSeen = target.flashes; // expect: PCS0902
        }
        if (age == 2)
        {
            target.StartCoroutine(target.Flash()); // expect: PCS0915
            // The spare's coroutine is the spare's: it ends with the spare
            spare.StartCoroutine(spare.Watch()); // expect: PCS0904 PCS0915
            Destroy(spare.gameObject);
        }
        if (age == 3) routine = target.StartCoroutine(target.Flash()); // expect: PCS0915
        if (age == 4) target.StopCoroutine(routine);
        if (age == 5) target.Hit();
        if (age == 6) target.StartCoroutine(target.Watch()); // expect: PCS0904 PCS0915
        if (age == 7) target.StartCoroutine(target.Flash()); // expect: PCS0915
        // ...and the target's coroutines go on without this object
        if (age == 8) Destroy(gameObject);
    }
}
