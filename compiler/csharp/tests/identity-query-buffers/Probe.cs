// The rest of Physics' NonAlloc queries, into a local array and a static one: an overlap box around the three crates
// into a local array of 2, which keeps two of them (`Length` is 2, the array's), and into one of 1 made where it's
// handed, whose count is 1; one that finds nothing, after which the array's first reads none here (Unity's array still
// holds what the call before put there); the casts and the capsule overlap; and one around the lamp, which turns
// itself off.

using PurrNet.Cheetah;
using UnityEngine;

public class Probe : SimulatedIdentity
{
    public int boxed, room, none, swept, sweptAlong, boxSwept, pill, capsule, lit, inOne;
    public bool twoFound, firstIsNone;
    static readonly RaycastHit[] cast = new RaycastHit[8];

    [Simulate]
    void Ask()
    {
        Collider[] found = new Collider[2];
        boxed = Physics.OverlapBoxNonAlloc(transform.position + new Vector3(4, 0, 0), Vector3.one * 3, found);
        room = found.Length;
        inOne = Physics.OverlapBoxNonAlloc(transform.position + new Vector3(4, 0, 0), Vector3.one * 3, new Collider[1]);
        twoFound = found[0] != null && found[1] != null && found[0] != found[1];
        none = Physics.OverlapSphereNonAlloc(transform.position + new Vector3(0, 50, 0), 0.5f, found);
        firstIsNone = found[0] == null;

        Vector3 low = transform.position + new Vector3(0, -0.5f, 0), high = transform.position + new Vector3(0, 0.5f, 0);
        swept = Physics.SphereCastNonAlloc(transform.position, 0.25f, Vector3.right, cast, 10f);
        sweptAlong = Physics.SphereCastNonAlloc(new Ray(transform.position, Vector3.right), 0.25f, cast, 10f, -1, QueryTriggerInteraction.Ignore);
        boxSwept = Physics.BoxCastNonAlloc(transform.position, Vector3.one * 0.25f, Vector3.right, cast, Quaternion.identity, 10f);
        pill = Physics.CapsuleCastNonAlloc(low, high, 0.25f, Vector3.right, cast, 10f);
        capsule = Physics.OverlapCapsuleNonAlloc(low + new Vector3(4, 0, 0), high + new Vector3(4, 0, 0), 2f, found);
        lit = Physics.OverlapSphereNonAlloc(new Vector3(40, 0, 0), 1f, found);
    }
}
