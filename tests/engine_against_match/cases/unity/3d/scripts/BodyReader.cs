using PurrNet.Cheetah;
using UnityEngine;

// What a body says of itself
public class BodyReader : SimulatedIdentity
{
    public Vector3 at, speed, spin, center, worldCenter, pointSpeed;
    public float mass, drag, angularDrag;
    public bool kinematic, falls;
    PurrRigidbody body;

    void Awake() { body = GetComponent<PurrRigidbody>(); }

    [Simulate]
    void FixedUpdate()
    {
        at = body.position;
        speed = body.linearVelocity;
        spin = body.angularVelocity;
        center = body.centerOfMass;
        worldCenter = body.worldCenterOfMass;
        pointSpeed = body.GetPointVelocity(transform.position + Vector3.right);
        mass = body.mass;
        drag = body.linearDamping;
        angularDrag = body.angularDamping;
        kinematic = body.isKinematic;
        falls = body.useGravity;
    }
}
