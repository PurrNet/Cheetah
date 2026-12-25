// What a reference to another entity refuses: each line says what to write instead.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Reaches : SimulatedIdentity
{
    public Body target;
    public Shield guard;
    public int seen;
    public List<Shield> shields = new List<Shield>();

    // A method that reaches more of its entity than its own fields, called for another entity, is handed that entity's
    // (tests/identity-reach-others): moving its transform keeps the caller on one thread, inside a larger expression
    // too, where the call is made on the line before (tests/identity-reach-inline). Not as the tick started, whose
    // transform nothing changes and of which each entity's own place is kept
    [Simulate]
    void Pushes() => target.Shove(1); // expect: PCS0903

    [Simulate]
    void PushedBefore() => target.Previous().Shove(1); // expect: PCS0528

    [Simulate]
    void UpBefore() => seen = (int)target.Previous().Up(); // expect: PCS0515

    [Simulate]
    void ReadHeight()
    {
        if (target != null) seen = (int)target.Up();
    }

    [Simulate]
    void Lifted() => seen = (int)target.Lift(1); // expect: PCS0903

    // A change through a reference is a statement of its own: a field, a helper handed the component to change, the
    // other entity's transform. (A method of the other's that changes it is made on the line before, into a local:
    // tests/identity-reach-inline)
    [Simulate]
    void Nested() => seen = (int)(target.mass = 2); // expect: PCS0528

    [Simulate]
    void NestedCall() => seen = guard.Take(1) + 1;

    [Simulate]
    void NestedHelper() => seen = Others.Drain(guard) + 1; // expect: PCS0528

    [Simulate]
    void NestedMove() => seen = (int)(target.transform.localPosition = Vector3.zero).x; // expect: PCS0528

    // The entity as the tick started is read: nothing changes it
    [Simulate]
    void Before() => target.Previous().mass = 2; // expect: PCS0528

    [Simulate]
    void BeforeCall() => guard.Previous().Take(1); // expect: PCS0528

    [Simulate]
    void BeforeHelper() => Others.Drain(guard.Previous()); // expect: PCS0528

    [Simulate]
    void BeforeMove() => target.Previous().transform.localPosition = Vector3.zero; // expect: PCS0528

    // (What the methods above would call, called where it lowers)
    [Simulate]
    void Takes() => guard.Take(1);

    // Nothing, handed to a method that reads the fields of what it is handed
    [Simulate]
    void Nothing() => seen = Others.Weigh(null); // expect: PCS0528

    // (`?.` kept in a local lowers since step 3a, to a `T?` made by statements: ../identity-nulls has every form,
    // and Nulls.cs here the uses that are still refused)
    [Simulate]
    void Maybe()
    {
        var left = guard?.left;
        seen = left ?? 0;
    }

    // Another entity's place in the world lowers (tests/identity-places): not as the tick started, of which each
    // entity's own values are kept; nor changed inside a larger expression or as the tick started. Its angles are
    // read and set whole (tests/identity-joins), and never changed in place
    [Simulate]
    void Places() => seen = (int)target.Previous().transform.position.x; // expect: PCS0515

    [Simulate]
    void Turned() => seen = (int)target.Previous().transform.TransformPoint(Vector3.zero).x; // expect: PCS0515

    [Simulate]
    void Inside() => seen = (int)(target.transform.position = Vector3.zero).x; // expect: PCS0528

    [Simulate]
    void Then() => target.Previous().transform.position = Vector3.zero; // expect: PCS0528

    [Simulate]
    void Angles() => target.transform.localEulerAngles += Vector3.up; // expect: PCS0515 PCS0903

    // A search of the children with a list to fill: the simulation's gives the list
    [Simulate]
    void Below() => target.GetComponentsInChildren(true, shields); // expect: PCS0513
}

public class HeightDisplay : MonoBehaviour
{
    public float ShowHeight(Body target) => target.Up(); // expect: PCS0506
    public float ChangeHeight(Body target) => target.Lift(1); // expect: PCS0506
}
