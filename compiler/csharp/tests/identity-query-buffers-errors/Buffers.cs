// The arrays Unity's NonAlloc queries fill, used where they can't be the method's own list (Lowerer.Unity.Physics.
// Buffers.cs): each refused where it's used, with the line to write. What a buffer holds is the tick's own, from the
// call above the read in the same method: never kept between methods or ticks. An array made where it is handed is
// held to its length, which is to be a number there.

using PurrNet.Cheetah;
using UnityEngine;

public class Buffers : SimulatedIdentity
{
    public int seen;
    public Collider[] shown = new Collider[4];
    static readonly int size = 4;
    Collider[] kept = new Collider[8];
    Collider[] sized = new Collider[size];
    RaycastHit[] hits = new RaycastHit[4];

    [Simulate]
    void Fills()
    {
        seen += Physics.OverlapSphereNonAlloc(Vector3.zero, 1, shown); // expect: PCS0533
        seen += Physics.OverlapSphereNonAlloc(Vector3.zero, 1, sized); // expect: PCS0533
        if (kept[0] != null) seen++; // expect: PCS0533
        int n = Physics.OverlapSphereNonAlloc(Vector3.zero, 1, kept);
        foreach (var c in kept) // expect: PCS0533
            seen++;
        kept[0] = null; // expect: PCS0533
        seen += Count(kept); // expect: PCS0533
        seen += n + kept.Length;
        seen += Physics.OverlapSphereNonAlloc(Vector3.zero, 1, new Collider[seen]); // expect: PCS0533
    }

    [Simulate]
    void Reads()
    {
        if (kept[1] != null) seen++; // expect: PCS0533
        if (seen > 2)
            Physics.RaycastNonAlloc(Vector3.zero, Vector3.up, hits);
        seen += (int)hits[0].distance; // expect: PCS0533
    }

    int Count(Collider[] given) => given.Length;
}
