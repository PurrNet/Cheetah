// Its own Rigidbody by two names: beside it, and by a field that code found, which may be any object's. What a line sets
// by one name, the line after it reads by the other: a meter a second faster along y each tick, and 2 or 3 kilograms.

using PurrNet.Cheetah;
using UnityEngine;

public class Twin : SimulatedIdentity
{
    public PurrRigidbody mine;
    public int ticks;
    public float mass, massSet;
    public Vector3 moving, movingSet, both;

    [Simulate]
    void Find()
    {
        if (mine != null) return;
        foreach (var each in Object.FindObjectsByType<PurrRigidbody>(FindObjectsSortMode.None)) // expect: PCS0933
            if (each.gameObject == gameObject) mine = each;
    }

    [Simulate, After(nameof(Find))]
    void Change()
    {
        if (mine == null) return; // expect: PCS0902
        ticks += 1;
        moving = mine.linearVelocity; // expect: PCS0902
        GetComponent<PurrRigidbody>().linearVelocity = moving + Vector3.up;
        movingSet = mine.linearVelocity; // expect: PCS0902
        mass = mine.mass; // expect: PCS0902
        GetComponent<PurrRigidbody>().mass = mass == 2 ? 3 : 2;
        massSet = mine.mass; // expect: PCS0902
        both = mine.linearVelocity + GetComponent<PurrRigidbody>().linearVelocity; // expect: PCS0902
    }
}
