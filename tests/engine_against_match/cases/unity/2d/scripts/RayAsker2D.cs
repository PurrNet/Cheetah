using PurrNet.Cheetah;
using UnityEngine;

// A query in each tick from its own place. `how`: 0 a ray, 1 a circle, 2 a box, 3 a capsule
public class RayAsker2D : SimulatedIdentity
{
    public Vector2 way = Vector2.right;
    public int how;
    public LayerMask mask = -1;
    public bool hit;
    public float distance, fraction;
    public Vector2 point, normal;

    [Simulate]
    void FixedUpdate()
    {
        Vector2 from = transform.position;
        RaycastHit2D it;
        if (how == 0) it = Physics2D.Raycast(from, way, 100, mask);
        else if (how == 1) it = Physics2D.CircleCast(from, 0.3f, way, 100, mask);
        else if (how == 2) it = Physics2D.BoxCast(from, new Vector2(0.6f, 0.4f), 10, way, 100, mask);
        else it = Physics2D.CapsuleCast(from, new Vector2(0.4f, 1), CapsuleDirection2D.Vertical, 0, way, 100, mask);
        hit = it.collider != null;
        distance = it.distance;
        fraction = it.fraction;
        point = it.point;
        normal = it.normal;
    }
}
