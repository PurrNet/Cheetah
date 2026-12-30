using PurrNet.Cheetah;
using UnityEngine;

// What a body says of itself
public class BodyReader2D : SimulatedIdentity
{
    public Vector2 at, speed, center, worldCenter, pointSpeed;
    public float turned, spin, mass, inertia, drag, falls;
    public bool asleep;
    PurrRigidbody2D body;

    void Awake() { body = GetComponent<PurrRigidbody2D>(); }

    [Simulate]
    void FixedUpdate()
    {
        at = body.position;
        turned = body.rotation;
        speed = body.linearVelocity;
        spin = body.angularVelocity;
        center = body.centerOfMass;
        worldCenter = body.worldCenterOfMass;
        pointSpeed = body.GetPointVelocity(transform.position + Vector3.right);
        mass = body.mass;
        inertia = body.inertia;
        drag = body.linearDamping;
        falls = body.gravityScale;
        asleep = body.IsSleeping();
    }
}
