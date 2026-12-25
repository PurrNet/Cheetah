// Unity's Physics2D queries ask the Box2D package's world (Lowerer.Unity.Physics2D.Queries.cs): what they don't carry
// is said, with why and what to write, each once.

using PurrNet.Cheetah;
using UnityEngine;

public class Asks2DQueries : SimulatedIdentity
{
    public int hp;
    public float depth;
    public ContactFilter2D filter;

    // A query asks the world a method is handed, which a property, lowered where it is read, is in none of
    public bool Grounded => Physics2D.Raycast(Vector2.zero, Vector2.down); // expect: PCS0521
    // ...and so is the list of pairs of colliders that never touch, which IgnoreCollision changes
    public bool Apart => Physics2D.GetIgnoreCollision(null, null); // expect: PCS0521
    // ...and so is the layer matrix, where the code changes it
    public bool Layered => Physics2D.GetIgnoreLayerCollision(8, 9); // expect: PCS0521

    [Simulate]
    void Asks()
    {
        hp += Physics2D.OverlapPointNonAlloc(Vector2.zero, null); // expect: PCS0533
        hp += Physics2D.OverlapPoint(Vector2.zero, filter, (Collider2D[])null); // expect: PCS0533
        if (Physics2D.Raycast(Vector2.zero, Vector2.up, 5, 1, depth)) hp += 1; // expect: PCS0533
        if (Physics2D.queriesHitTriggers) hp += 1; // expect: PCS0533
        hp += Physics2D.OverlapCapsuleAll(Vector2.zero, Vector2.one, (CapsuleDirection2D)(hp % 2), 0).Length; // expect: PCS0533
        if (Physics2D.OverlapPoint(Vector2.zero).density > 1) hp += 1; // expect: PCS0533
        if (Physics2D.GetRayIntersection(new Ray(Vector3.zero, Vector3.forward))) hp += 1; // expect: PCS0533
        Physics2D.IgnoreLayerCollision(8, 40); // expect: PCS0533
        Physics2D.Simulate(0.02f); // expect: PCS0533
        if (Grounded) hp += 1;
        if (Apart) hp += 1;
        if (Layered) hp += 1;
        // A ContactFilter2D's depth, which the simulation's 2D bodies don't have, NoFilter asked for its value, and the
        // questions of a filter not built
        var rb = GetComponent<PurrRigidbody2D>();
        filter.useDepth = true; // expect: PCS0533
        if (filter.NoFilter().useTriggers) hp += 1; // expect: PCS0533
        if (filter.IsFilteringTrigger(GetComponent<Collider2D>())) hp += 1; // expect: PCS0533
        // How Unity shows a body between its steps: a set of its own does nothing, and there is nothing to read
        rb.interpolation = hp > 0 ? RigidbodyInterpolation2D.Interpolate : RigidbodyInterpolation2D.None;
        if (rb.interpolation == RigidbodyInterpolation2D.None) hp += 1; // expect: PCS0533
        // The questions of a shape somewhere else, and a ColliderDistance2D changed
        var own = GetComponent<Collider2D>();
        var apart = own.Distance(Vector2.zero, 0, own, Vector2.one, 0); // expect: PCS0533
        depth = Physics2D.Distance(own, Vector2.zero, 0, own, Vector2.one, 0).distance; // expect: PCS0533
        apart.distance = 1; // expect: PCS0533
        var made = new ColliderDistance2D { isValid = true }; // expect: PCS0141
        if (made.isValid) hp += 1;
        // A collider's and a body's casts from somewhere else, and a ray's depths
        var hits = new RaycastHit2D[4];
        hp += rb.Cast(Vector2.zero, 0, Vector2.right, new System.Collections.Generic.List<RaycastHit2D>()); // expect: PCS0533
        hp += own.Raycast(Vector2.right, hits, 5, 1, depth); // expect: PCS0533
    }
}
