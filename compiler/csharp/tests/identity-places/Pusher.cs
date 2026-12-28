using PurrNet.Cheetah;
using UnityEngine;

// Changes of another entity's Transform: each is an Edit of it, whose block holds the Transform, so what it reads of
// that entity is read where it is and only its parents through the World. A Transform is the engine's own component,
// which is changed for one entity at a time: the hint on the first says so (lines that follow one another and read no
// other entity's Transform are one Edit; one that does is an Edit of its own, as that entity may be under this one).
public class Pusher : SimulatedIdentity
{
    public Mark target;
    public Mark other;
    public Vector3 at;
    public Vector3 aim;
    public Quaternion facing;
    public float turn = 90;

    [Simulate]
    void Sets()
    {
        target.transform.position = at; // expect: PCS0903 PCS0938
        target.transform.rotation = facing;
        target.transform.rotation *= facing;
        target.transform.eulerAngles = aim;
        target.transform.localEulerAngles = aim;
        target.transform.forward = aim;
    }

    [Simulate]
    void Moves()
    {
        target.transform.Translate(aim); // expect: PCS0903 PCS0938
        target.transform.Translate(aim, Space.World);
        target.transform.Translate(aim, other.transform); // expect: PCS0938
        target.transform.Translate(aim, transform);
    }

    [Simulate]
    void Turns()
    {
        target.transform.Rotate(0, turn, 0); // expect: PCS0903 PCS0938
        target.transform.Rotate(aim, Space.World);
        target.transform.LookAt(transform);
        target.transform.LookAt(other.transform); // expect: PCS0938
        target.transform.LookAt(at, Vector3.up);
    }

    [Simulate]
    void Orbits()
    {
        target.transform.RotateAround(transform.position, Vector3.up, turn); // expect: PCS0903 PCS0938
    }

    [Simulate]
    void Places()
    {
        target.transform.SetPositionAndRotation(at, facing); // expect: PCS0903 PCS0938
        target.transform.SetLocalPositionAndRotation(at, facing);
    }
}
