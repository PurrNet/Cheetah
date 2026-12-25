// A collider in the simulation's code (Lowerer.Unity.Physics2D.Colliders.cs): an object turns its own collider, and
// what isn't carried is said with what to write. A field kept as a body's is (Lowerer.Unity.Physics.Kept.cs): the
// object's own where every assignment is its own GetComponent; one the Inspector may set is a reference to whichever
// collider it names, which may be none.

using PurrNet.Cheetah;
using UnityEngine;

public class Colliders2D : SimulatedIdentity
{
    public bool on;
    public Collider2D shown;
    public Collider2D given;
    Collider2D own;

    void Start()
    {
        if (shown == null) shown = GetComponent<Collider2D>(); // expect: PCS0506
        own = GetComponent<Collider2D>();
    }

    [Simulate]
    void Turn()
    {
        shown.enabled = false;
        given.enabled = false;
        var found = Physics2D.OverlapPoint(Vector2.zero);
        if (found != null) found.enabled = false;
        if (found != null) found.isTrigger = true;
        on = !(own.enabled = true); // expect: PCS0533
        own.enabled |= true; // expect: PCS0533
        var box = GetComponent<BoxCollider2D>();
        if (TryGetComponent(out Collider2D held)) on = true;
        own = GetComponent<Collider2D>();
        on = (own = GetComponent<Collider2D>()) != null; // expect: PCS0533
    }
}
