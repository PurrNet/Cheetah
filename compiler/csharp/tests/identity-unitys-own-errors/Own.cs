// Unity's own Rigidbody and joints in a simulated class's code: the bodies and joints of Unity's physics, which the
// match doesn't have. Each is refused with the line to write, once a line: a field, a parameter and a local where it
// is declared, and never again where it is used. What only this machine's code names is plain C#, and isn't read.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Own : SimulatedIdentity
{
    public Rigidbody target; // expect: PCS0533
    public HingeJoint door; // expect: PCS0533
    public List<Rigidbody> pile; // expect: PCS0533
    // (this machine's alone: a [View] method's and a View's)
    public Rigidbody shown;
    public float mass;

    // The fields, said where they are declared and not here
    [Simulate]
    void Fields()
    {
        target.AddForce(Vector3.up);
        mass = target.mass;
        if (target != null) mass = 1;
        door.useMotor = true;
        mass = door.connectedBody.mass;
        mass = pile.Count;
        pile[0].WakeUp();
    }

    [Simulate]
    void Asked()
    {
        var body = GetComponent<Rigidbody>(); // expect: PCS0510
        // (the local: said on its line above, and no more)
        body.AddForce(Vector3.up);
        body.mass = 2;
        mass = body.mass;
        if (body != null && !body) mass = 0;
        Push(body);
        if (TryGetComponent<Rigidbody>(out var found)) mass = found.mass; // expect: PCS0510
        if (HasComponent<Rigidbody>()) mass = 1; // expect: PCS0510
        var hinge = GetComponent<HingeJoint>(); // expect: PCS0510
        hinge.useSpring = true;
        var under = GetComponentInChildren<Rigidbody>(); // expect: PCS0510
        var above = GetComponentInParent<Rigidbody>(); // expect: PCS0510
        gameObject.AddComponent<Rigidbody>(); // expect: PCS0510
        gameObject.AddComponent<FixedJoint>(); // expect: PCS0510
        Rigidbody none = null; // expect: PCS0533
        mass = Found().mass;
    }

    void Push(Rigidbody pushed) // expect: PCS0533
    {
        pushed.AddForce(Vector3.up);
    }

    Rigidbody Found() => target; // expect: PCS0533

    // The members of Unity's that hand one back, each with the line that gives the match's
    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        var hit = collision.rigidbody; // expect: PCS0533
        hit.AddForce(Vector3.up);
        if (collision.body != null) mass = 1; // expect: PCS0533
        mass = collision.collider.attachedRigidbody.mass; // expect: PCS0533
    }

    [On<Events.Touched>]
    void OnTriggerEnter(Collider other)
    {
        mass = other.attachedRigidbody.mass; // expect: PCS0533
    }

    [Simulate]
    void Rays()
    {
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit, 10f))
            mass = hit.rigidbody.mass; // expect: PCS0533
    }

    [Simulate]
    void Made()
    {
        var made = new Rigidbody(); // expect: PCS0533
        var type = typeof(HingeJoint); // expect: PCS0533
        foreach (var each in FindObjectsOfType<Rigidbody>()) // expect: PCS0510
            each.AddForce(Vector3.up);
    }

    // This machine's own code: plain C#, where Unity's body is Unity's
    [View]
    void Show()
    {
        if (shown != null) shown.AddForce(Vector3.up);
    }

    [Simulate]
    void Showing()
    {
        View(() => shown.WakeUp());
    }
}
