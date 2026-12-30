using PurrNet.Cheetah;
using UnityEngine;

// Turns the others' scripts: twice off and twice on (the second of each changes nothing), by a value, back on after
// it turned itself off, destroyed while it is off; and of the two saved off (as the bake makes them), the one on an
// object that is on enabled, and the one on an object saved off woken, then enabled. Reads what it turned.
public class Toggler : SimulatedIdentity
{
    public Glow a, b, c;
    public int age, seenOff, bOff, bothOn;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 3 || age == 4) a.enabled = false; // expect: PCS0938
        if (age == 6 || age == 7) a.enabled = true;
        b.enabled = age < 10 || age > 12; // expect: PCS0938
        if (age == 8) c.enabled = true; // expect: PCS0938
        if (age == 11) c.enabled = false;
        if (age == 14) Destroy(c.gameObject);
        seenOff += a.enabled ? 0 : 1;
        if (!b.enabled) bOff += 1;
        if (a.isActiveAndEnabled) bothOn += 1;
        if (age != 5 && age != 7 && age != 9 && age != 16) return;
        foreach (var saved in FindObjectsByType<Glow>(FindObjectsInactive.Include, FindObjectsSortMode.None)) // expect: PCS0933
        {
            if (age == 5 && saved.mark == 4) saved.enabled = true;
            if (age == 7 && saved.mark == 5) saved.gameObject.SetActive(true);
            if (age == 9 && saved.mark == 5) saved.enabled = true;
            if (age == 16 && saved.mark == 6) saved.enabled = true; // Off since it woke: it starts now
        }
    }
}
