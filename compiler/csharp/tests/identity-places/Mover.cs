using PurrNet.Cheetah;
using UnityEngine;

// Changes of the entity's own Transform. What is set in the world's space is kept as the entity's own (its
// localRotation, after undoing its parents'). Reading what is above the entity while changing its own keeps a method
// on one thread only where an entity it runs for can be under another it runs for, which the whole game decides and
// purrc knows: nothing here is under anything, so these run across threads and no line has the hint PCS0908, which is
// held to purrc's schedule (identity-places-asked has it said, of a link under a link). A read of another entity's
// place asks the same (PCS0902): `target` says its class, so none is said here (identity-typed-hints has it said).
public class Mover : SimulatedIdentity
{
    public Mark target;
    public Vector3 at;
    public Vector3 aim;
    public Quaternion facing;
    public float turn = 90;

    [Simulate]
    void Sets()
    {
        transform.rotation = facing;
        transform.rotation *= Quaternion.Euler(0, turn, 0);
        transform.eulerAngles = new Vector3(0, turn, 0);
        transform.forward = aim;
        transform.up = aim;
        transform.right = aim;
    }

    // Translate's default is along the entity's own axes as they are in the world; a Transform says whose axes
    [Simulate]
    void Moves()
    {
        transform.Translate(aim);
        transform.Translate(0, 1, 0);
        transform.Translate(aim, Space.Self);
        transform.Translate(aim, target.transform); // expect: PCS0938
        transform.Translate(aim, null);
    }

    // Rotate about the world's axes is the turn after the rotation in the world
    [Simulate]
    void Turns()
    {
        transform.Rotate(aim, Space.World);
        transform.Rotate(Vector3.up, turn, Space.World);
        transform.Rotate(0, turn, 0, Space.World);
    }

    [Simulate]
    void Looks()
    {
        transform.LookAt(at);
        transform.LookAt(at + aim, Vector3.up);
        transform.LookAt(target.transform); // expect: PCS0938
        transform.LookAt(target.transform, aim);
    }

    [Simulate]
    void Orbits()
    {
        transform.RotateAround(at, Vector3.up, turn * Match.deltaTime);
        transform.RotateAround(target.transform.position, aim, turn); // expect: PCS0938
    }

    [Simulate]
    void Places()
    {
        transform.SetPositionAndRotation(at, facing);
    }

    // The everyday line: forward is in the world's space, which the method reads above its own entity while it moves.
    // Nothing is above a Mover: across threads, with no lookup
    [Simulate]
    void Advance() => transform.position += transform.forward * Match.deltaTime;

    // ...and the same for an entity with no parent, in its own values
    [Simulate]
    void AdvanceAlone() => transform.localPosition += transform.localRotation * Vector3.forward * Match.deltaTime;
}
