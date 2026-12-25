// Unity's PhysicsMaterial2D and a Collider2D's offset from code (Lowerer.Unity.Physics2D.Materials.cs): what the
// simulation doesn't carry is said, with why and what to write, each once.

using PurrNet.Cheetah;
using UnityEngine;

public class Materials2D : SimulatedIdentity
{
    public int hp;
    public PhysicsMaterial2D ice, rubber;
    public Materials2D target;

    // A material asset changed: in Unity every collider that has it
    [Simulate]
    void Freeze() => ice.friction = 0; // expect: PCS0533

    // Which material a field holds: the Inspector's
    [Simulate]
    void Swap() => ice = rubber; // expect: PCS0533

    // Another object's collider given a material, with no test that it has one
    [Simulate]
    void Theirs() => target.GetComponent<Collider2D>().sharedMaterial = ice;

    // The body's material: its colliders' that have none of their own
    [Simulate]
    void Body() => GetComponent<PurrRigidbody2D>().sharedMaterial = ice; // expect: PCS0533

    // An offset moved by a compound assignment
    [Simulate]
    void Nudge() => GetComponent<Collider2D>().offset += Vector2.up; // expect: PCS0533

    // ...and set inside a larger expression
    [Simulate]
    void Inside() => hp = (GetComponent<Collider2D>().offset = Vector2.up).x > 0 ? 1 : 0; // expect: PCS0533
}
