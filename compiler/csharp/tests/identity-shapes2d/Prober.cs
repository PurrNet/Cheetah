// Unity's 2D questions of a collider's shape, asked of a box a meter across held still at (0, 3), over a floor whose
// top is at nothing, with a ball a meter across at (3, 3), on its second tick, of the world the first's step left. As
// Unity's 2D answers (measured): OverlapPoint with no skin, so a point on the
// box's edge is in it and one 5 mm out isn't; ClosestPoint and Distance with Unity's Default Contact Offset, 0.01, on
// polygons and none on circles; a point in it is its own closest; two faces across from each other meet at the middle
// of where they are; the normal goes from the other to this one. A ColliderDistance2D made with nothing is not valid.

using PurrNet.Cheetah;
using UnityEngine;

public class Prober : SimulatedIdentity
{
    public int ticks;
    public bool onEdge, outBy5mm, bodyHas;
    public Vector2 above, own, below, bodyBelow;
    public float toFloor, toBall, askedToFloor;
    public Vector2 floorNormal, floorPointA, floorPointB, ballNormal;
    public bool floorValid, overlapped, emptyValid;

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 2)
            return;
        var rb = GetComponent<PurrRigidbody2D>();
        var box = GetComponent<Collider2D>();
        var floor = Physics2D.OverlapPoint(new Vector2(3, -0.5f));
        var ball = Physics2D.OverlapPoint(new Vector2(3, 3));
        onEdge = box.OverlapPoint(new Vector2(0.5f, 3));
        outBy5mm = box.OverlapPoint(new Vector2(0.505f, 3));
        bodyHas = rb.OverlapPoint(new Vector2(0, 3.2f));
        above = box.ClosestPoint(new Vector2(0, 5));
        own = rb.ClosestPoint(rb.position);
        below = Physics2D.ClosestPoint(new Vector2(0, 1), box);
        bodyBelow = rb.ClosestPoint(position: new Vector2(0.2f, 1));
        ColliderDistance2D apart = box.Distance(floor);
        toFloor = apart.distance;
        floorNormal = apart.normal;
        floorPointA = apart.pointA;
        floorPointB = apart.pointB;
        floorValid = apart.isValid;
        overlapped = apart.isOverlapped;
        var fromBall = rb.Distance(ball);
        toBall = fromBall.distance;
        ballNormal = fromBall.normal;
        askedToFloor = Physics2D.Distance(box, floor).distance;
        var empty = new ColliderDistance2D();
        emptyValid = empty.isValid;
    }
}
