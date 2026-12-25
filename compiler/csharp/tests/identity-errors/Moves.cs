using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Moves : SimulatedIdentity
{
    public Vector3 velocity;

    // What is in the world's space lowers (tests/identity-places); these are what is still refused of it. Angles are
    // set whole and read whole (tests/identity-joins), and never changed in place
    [Simulate]
    void WorldAngles() => transform.eulerAngles += velocity; // expect: PCS0515

    // What is above the entity and under it lowers (tests/identity-hierarchy, tests/identity-children), and a child
    // found by a name the code names (tests/identity-names); a name worked out while the game runs is refused
    [Simulate]
    void Named()
    {
        string which = "Muzzle";
        velocity = transform.Find(which).position; // expect: PCS0509
    }

    // ...and the order among them, but for an entity's place and a move to the last place (tests/identity-names)
    [Simulate]
    void First() => transform.SetAsFirstSibling(); // expect: PCS0515

    // A parent is set in a statement of its own
    [Simulate]
    void Inside()
    {
        if ((transform.parent = null) == null) velocity.x = 0; // expect: PCS0528
    }

    [Simulate]
    void Named2() => transform.SetParent(parent: null, worldPositionStays: false); // expect: PCS0515

    // A direction is set whole
    [Simulate]
    void Whole() => transform.forward += velocity; // expect: PCS0515

    // The forms over a Span
    [Simulate]
    void Many()
    {
        System.Span<Vector3> points = default; // expect: PCS0300
        transform.TransformPoints(points); // expect: PCS0515
    }

    [Simulate]
    void Angle() => transform.localEulerAngles += velocity; // expect: PCS0515

    [Simulate]
    void Names() => transform.Translate(translation: velocity, relativeTo: Space.World); // expect: PCS0515

    static readonly Space Chosen = Space.World;

    [Simulate]
    void Either() => transform.Translate(velocity, Chosen); // expect: PCS0515

    // A path with an empty name, and one from the scene's top, which is GameObject.Find's
    [Simulate]
    void Paths()
    {
        if (transform.Find("Body//Gun") != null) velocity.x = 1; // expect: PCS0509
        if (transform.Find("/Body") != null) velocity.x = 2; // expect: PCS0509
        transform.SetSiblingIndex(0); // expect: PCS0515
    }
}
