using PurrNet.Cheetah;
using UnityEngine;

// Asks its collider of points, touches and another's distance
public class Distances2D : SimulatedIdentity
{
    public GameObject other;
    public Vector2 from = new Vector2(3, 1), closest;
    public bool inside, touches, touchesLayers;
    public float distance;
    public int cast;
    RaycastHit2D[] hits = new RaycastHit2D[4];

    [Simulate]
    void FixedUpdate()
    {
        Collider2D its = GetComponent<Collider2D>(), theirs = other.GetComponent<Collider2D>();
        closest = its.ClosestPoint(from);
        inside = its.OverlapPoint(transform.position);
        touches = its.IsTouching(theirs);
        touchesLayers = its.IsTouchingLayers(1);
        distance = its.Distance(theirs).distance;
        cast = its.Cast(Vector2.right, hits, 10);
    }
}
