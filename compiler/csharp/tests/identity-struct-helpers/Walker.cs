// A struct's method that asks Unity's Physics, the clock, a static or a lookup through functions of its own calls: what
// those reach is passed to it, as what it asks itself is.
using PurrNet.Cheetah;
using UnityEngine;

public class Walker : SimulatedIdentity
{
    public static int Asked;

    public GameObject friend;
    public bool ground, deep, seen;
    public float moved;
    public int walkers;
    Feet feet;

    [Simulate]
    void Tick()
    {
        ground = feet.Direct(transform.position) && feet.ViaHelper(transform.position);
        deep = feet.Deep(transform.position);
        moved = feet.Step(2f);
        walkers = feet.Others();
        if (friend != null && friend.TryGetComponent(out ILook look))
            seen = feet.Sees(look);
    }
}
