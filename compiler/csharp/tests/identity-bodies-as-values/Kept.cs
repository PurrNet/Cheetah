// The object's own body and its own wheel used as a value: put in a field, a list or a local, compared with another's,
// handed on. Each is the entity it is on, where a member of it is asked of the component the method is handed.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Kept : SimulatedIdentity
{
    public Kept beside;
    public PurrRigidbody body;
    public PurrWheelCollider wheel;
    public List<PurrRigidbody> bodies = new List<PurrRigidbody>();
    public List<PurrWheelCollider> wheels = new List<PurrWheelCollider>();
    public bool same, other, asked;
    PurrRigidbody rb;
    PurrWheelCollider own;

    void Awake()
    {
        rb = GetComponent<PurrRigidbody>();
        own = GetComponent<PurrWheelCollider>();
    }

    [Simulate]
    void Compared()
    {
        same = body == rb && wheel == own;
        other = body != GetComponent<PurrRigidbody>() || wheel != GetComponent<PurrWheelCollider>();
    }

    [Simulate]
    void Set()
    {
        body = rb;
        wheel = GetComponent<PurrWheelCollider>();
    }

    [Simulate]
    void Listed()
    {
        if (!bodies.Contains(rb))
            bodies.Add(rb);
        if (!wheels.Contains(own))
            wheels.Add(GetComponent<PurrWheelCollider>());
    }

    [Simulate]
    void Local()
    {
        var mine = GetComponent<PurrWheelCollider>();
        wheel = mine;
        if (mine == wheel)
            mine.brakeTorque = 1;
    }

    [Simulate]
    void Either()
    {
        var one = same ? body : rb;
        one.mass = 2;
        var turned = same ? wheel : own;
        turned.steerAngle = 3;
    }

    [Simulate]
    void Handed() => asked = Heavy(rb) && Driven(own);

    // What is beside the own body is on this object
    [Simulate]
    void Beside()
    {
        if (own.TryGetComponent(out PurrRigidbody there)) // expect: PCS0901
            asked = there.mass > 1;
    }

    static bool Heavy(PurrRigidbody of) => of.mass > 1;

    static bool Driven(PurrWheelCollider of) => of.motorTorque > 0;
}
