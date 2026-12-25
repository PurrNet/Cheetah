using PurrNet.Cheetah;
using UnityEngine;

// A turret under a hull (Hull.cs). The turret is given its parent through a reference, and the reference says its
// class (`Entity<Hull>`): purrc sees that only a hull is put above a turret, and no turret above another, so `Aim`,
// which writes its entity's place in the world, runs across threads and no hint is said of it. (While a reference
// was a plain entity, a turret could be under a turret for all purrc knew, `Aim` ran on one thread and the hint was
// said)
public class Turret : SimulatedIdentity
{
    public Hull hull;
    public Vector3 aim;

    [Simulate]
    void Mount()
    {
        if (transform.parent == null) transform.SetParent(hull.transform); // expect: PCS0938
    }

    [Simulate]
    void Aim() => transform.position += aim;
}
