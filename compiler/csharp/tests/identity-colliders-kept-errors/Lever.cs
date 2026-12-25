// A collider turned off or made a trigger in code that may name none, which is said with the test to write
// (once a field); and a set inside an expression, refused.

using PurrNet.Cheetah;
using UnityEngine;

public class Lever : SimulatedIdentity
{
    public Collider gate;
    public Collider hatch;
    Collider own;
    public int ticks;
    public bool solid;

    void Awake()
    {
        own = GetComponent<Collider>();
    }

    [Simulate]
    void Pull()
    {
        ticks += 1;
        if (hatch == null)
            hatch = GetComponent<Collider>();
        if (ticks == 4)
            gate.enabled = false;
        if (ticks == 6)
            gate.isTrigger = true;
        if (ticks == 7)
            hatch.isTrigger = true; // (the test above names it)
        if (Physics.Raycast(Vector3.zero, Vector3.up, out RaycastHit hit))
            solid = !hit.collider.isTrigger;
        own.isTrigger |= ticks > 3; // expect: PCS0533
    }
}
