using PurrNet.Cheetah;
using UnityEngine;

public class Climber : SimulatedIdentity
{
    public Mark target;
    public bool held, same, top, under;
    public Vector3 at;
    public int steps;

    // Read and tested: whether there is one, whether it is that entity
    [Simulate]
    void Reads()
    {
        held = transform.parent != null;
        same = transform.parent == target.transform;
        top = transform.root == transform;
        under = transform.IsChildOf(target.transform);
        if (transform.parent) steps += 1;
        if (!transform.parent) steps -= 1;
        if (transform.parent is null) steps = 0;
        if (transform.parent is not null) steps += 2;
    }

    // What is above is an entity: its place, its components, what is above it
    [Simulate]
    void Through()
    {
        at = transform.parent.position + transform.root.localPosition;
        if (transform.parent.TryGetComponent(out Mark mark)) steps += mark.ticks;
        held = transform.parent.parent == null;
        same = transform.parent.gameObject == target.gameObject;
        top = transform.root.parent == null;
    }

    // Set: the entity has its new parent when the tick ends
    [Simulate]
    void Sets()
    {
        if (steps == 1) transform.SetParent(target.transform); // expect: PCS0938
        if (steps == 2) transform.SetParent(target.transform, false);
        if (steps == 3) transform.parent = target.transform;
        if (steps == 4) transform.parent = null;
        if (steps == 5) transform.SetParent(null);
        if (steps == 6) transform.SetParent(target.transform.parent, held);
    }

    // Another entity's, through the reference
    [Simulate]
    void Others()
    {
        held = target.transform.parent == transform; // expect: PCS0938
        under = target.transform.IsChildOf(transform);
        at = target.transform.root.position; // expect: PCS0938
        if (steps == 7) target.transform.SetParent(transform);
        if (steps == 8) target.transform.parent = null;
    }

    // The parent's own values are changed as any other entity's are
    [Simulate]
    void Pushes()
    {
        transform.parent.localPosition = at; // expect: PCS0903
    }

    // In methods the tick's method calls
    [Simulate]
    void Calls()
    {
        if (Rooted()) Adopt();
    }

    bool Rooted() => transform.parent == null;

    void Adopt() => transform.SetParent(target.transform); // expect: PCS0938

    // Asked in a method that changes its own transform: the link up alone reads no entity's Transform, and the method
    // keeps its threads
    [Simulate]
    void Follows()
    {
        if (transform.parent != null) transform.localPosition = Vector3.zero;
    }
}
