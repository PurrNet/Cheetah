using PurrNet.Cheetah;
using UnityEngine;

// The single overlaps, and what they gave
public class SingleAsker2D : SimulatedIdentity
{
    public bool circle, box, point, area, line;
    public Vector3 whose;

    [Simulate]
    void FixedUpdate()
    {
        Vector2 at = transform.position;
        Collider2D it = Physics2D.OverlapCircle(at, 0.5f);
        circle = it != null;
        whose = circle ? it.transform.position : Vector3.zero;
        box = Physics2D.OverlapBox(at, Vector2.one, 0) != null;
        point = Physics2D.OverlapPoint(at) != null;
        area = Physics2D.OverlapArea(at - Vector2.one * 0.5f, at + Vector2.one * 0.5f) != null;
        line = Physics2D.Linecast(at, at + Vector2.right * 3).collider != null;
    }
}
