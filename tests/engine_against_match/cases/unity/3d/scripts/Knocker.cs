using PurrNet.Cheetah;
using UnityEngine;

// Reads each collision it has as Unity's pages do
public class Knocker : SimulatedIdentity
{
    public int hits, points;
    public Vector3 normal, point, relative;
    public float hardest, impulse;

    [On<Events.Touched>]
    void OnCollisionEnter(Collision collision)
    {
        hits++;
        points = collision.contactCount;
        ContactPoint contact = collision.GetContact(0);
        normal = contact.normal;
        point = contact.point;
        relative = collision.relativeVelocity;
        if (collision.relativeVelocity.magnitude > hardest) hardest = collision.relativeVelocity.magnitude;
        impulse = collision.impulse.magnitude;
    }
}
