using PurrNet.Cheetah;
using UnityEngine;

// Reads each collision it has as Unity's pages do
public class Knocker2D : SimulatedIdentity
{
    public int hits, points;
    public Vector2 normal, point, relative;

    [On<Events.Touched2D>]
    void OnCollisionEnter2D(Collision2D collision)
    {
        hits++;
        points = collision.contactCount;
        ContactPoint2D contact = collision.GetContact(0);
        normal = contact.normal;
        point = contact.point;
        relative = collision.relativeVelocity;
    }
}
