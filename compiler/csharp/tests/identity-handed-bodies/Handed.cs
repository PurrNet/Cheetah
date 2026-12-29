// What a body handed as a parameter is in each place a method can take one: read (after the step), named and not
// read (a filter), in a handler, beside a GetComponent of the same body (one binding), tested against null (it is
// there), sent somewhere and locked (the Target and the BodySettings come with it), named twice, `ref` and `in`
// (which say nothing more: what the code does with it says whether it is changed), beside a component of the
// game's, and in a constructor, which reads it.

using PurrNet.Cheetah;
using UnityEngine;

public struct Fuel : IComponent { public float left; }

public readonly ref struct BodyState
{
    public BodyState(PurrRigidbody body)
    {
        position = body.position;
        velocity = body.linearVelocity;
        com = body.centerOfMass;
        up = body.rotation * Vector3.up;
    }

    public readonly Vector3 position, velocity, com, up;
}

public class Handed : SimulatedIdentity
{
    public float speed;
    public int ticks, spawned;
    [Local] public float shown;

    [Simulate] void Watch(PurrRigidbody rb) => speed = rb.linearVelocity.magnitude;
    [Simulate] void Count(PurrRigidbody rb) { ticks++; }
    [On<Events.Spawned>] void OnSpawned(PurrRigidbody rb) { rb.mass = 3; spawned = 1; }

    [Simulate]
    void Both(PurrRigidbody rb)
    {
        var again = GetComponent<PurrRigidbody>();
        if (rb.IsSleeping()) again.WakeUp();
    }

    [Simulate] void Tested(PurrRigidbody rb) { if (rb != null) rb.linearDamping = 1; }

    [Simulate]
    void Sent(PurrRigidbody rb)
    {
        rb.MovePosition(rb.position + Vector3.forward);
        rb.constraints = RigidbodyConstraints.FreezeRotation;
    }

    [Simulate] void Twice(PurrRigidbody a, PurrRigidbody b) { a.angularDamping = b.linearDamping; }
    [Simulate] void ByRef(ref PurrRigidbody rb) { ticks++; }
    [Simulate] void ReadIn(in PurrRigidbody rb) => speed = rb.angularVelocity.magnitude;
    [Simulate] void Burn(PurrRigidbody rb, ref Fuel fuel) { if (fuel.left > 0) { fuel.left -= 1; rb.AddForce(Vector3.up); } }

    [Simulate]
    void Made(PurrRigidbody rb)
    {
        var state = new BodyState(rb);
        if (rb != null) speed = Vector3.Dot(state.velocity, state.up);
    }
}
