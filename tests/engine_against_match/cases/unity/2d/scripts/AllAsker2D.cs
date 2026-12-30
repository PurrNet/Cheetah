using PurrNet.Cheetah;
using UnityEngine;

// All that each query meets, from its own place toward +x or around it
public class AllAsker2D : SimulatedIdentity
{
    public float size = 0.6f;
    public int rays, lines, circles, boxes, capsules, inCircle, inBox, inCapsule, atPoint;
    public float first, last;

    [Simulate]
    void FixedUpdate()
    {
        Vector2 from = transform.position;
        RaycastHit2D[] hits = Physics2D.RaycastAll(from, Vector2.right, 100);
        rays = hits.Length;
        first = rays > 0 ? hits[0].distance : -1;
        last = rays > 0 ? hits[rays - 1].distance : -1;
        lines = Physics2D.LinecastAll(from, from + Vector2.right * 100).Length;
        circles = Physics2D.CircleCastAll(from, 0.3f, Vector2.right, 100).Length;
        boxes = Physics2D.BoxCastAll(from, new Vector2(0.6f, 0.4f), 0, Vector2.right, 100).Length;
        capsules = Physics2D.CapsuleCastAll(from, new Vector2(0.4f, 1), CapsuleDirection2D.Vertical, 0, Vector2.right, 100).Length;
        inCircle = Physics2D.OverlapCircleAll(from, size).Length;
        inBox = Physics2D.OverlapBoxAll(from, Vector2.one * size * 2, 0).Length;
        inCapsule = Physics2D.OverlapCapsuleAll(from, new Vector2(size, size * 2), CapsuleDirection2D.Vertical, 0).Length;
        atPoint = Physics2D.OverlapPointAll(from).Length;
    }
}
