using PurrNet.Cheetah;
using UnityEngine;

// Nothing is above a hull, so its place in the world is its own: `Roll` runs across threads and is told nothing.
public class Hull : SimulatedIdentity
{
    public Vector3 speed;

    [Simulate]
    void Roll() => transform.position += speed * Match.deltaTime;

    // A direction or a rotation in the world's space is read through whatever is above the entity, and nothing can be
    // above a hull: purrc gives `Steer` and `Face` their threads as it does `Roll` (what is above is nothing, and the
    // lookup is gone), and the hint PCS0908, held to the schedule as PCS0900 is, is not said. Link.cs has it said.
    [Simulate]
    void Steer() => transform.localPosition += transform.forward * Match.deltaTime;

    [Simulate]
    void Face() => transform.localRotation = transform.rotation * Quaternion.identity;

    // A turret's place in the world read while the hull's own changes. `turret` says its class, which no hull has,
    // and that alone would give `Tow` its threads (identity-places, Mover.cs: across threads, nothing said). But a
    // turret is under a hull (Turret.cs), so its place in the world is read through the hulls' Transforms, which `Tow`
    // changes: purrc keeps it on one thread, and PCS0902, which asks the schedule of a place as of any other read
    // through a reference that says another class, is said.
    public Turret turret;

    [Simulate]
    void Tow() => transform.localPosition += (turret.transform.position - transform.localPosition) * Match.deltaTime; // expect: PCS0902 PCS0938
}
