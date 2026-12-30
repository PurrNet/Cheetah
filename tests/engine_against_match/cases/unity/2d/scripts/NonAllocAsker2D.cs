using PurrNet.Cheetah;
using UnityEngine;

// The forms that fill an array of its own
public class NonAllocAsker2D : SimulatedIdentity
{
    public int rays, circles, overlaps, areas;
    RaycastHit2D[] hits = new RaycastHit2D[3];
    Collider2D[] found = new Collider2D[3];

    [Simulate]
    void FixedUpdate()
    {
        Vector2 from = transform.position;
        rays = Physics2D.RaycastNonAlloc(from, Vector2.right, hits, 100);
        circles = Physics2D.CircleCastNonAlloc(from, 0.3f, Vector2.right, hits, 100);
        overlaps = Physics2D.OverlapCircleNonAlloc(Vector2.zero, 20, found);
        areas = Physics2D.OverlapAreaAll(new Vector2(-3, -3), new Vector2(3, 3)).Length;
    }
}
