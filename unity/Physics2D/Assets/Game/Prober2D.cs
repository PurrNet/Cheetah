using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A kinematic box a meter across held still 3 over a floor of the Default layer, with a circle a meter across 2 to
    // its right as a child's collider, a ball 5 to its right and a box over its left side by 0.2, asking on its 3rd tick
    // the questions of a shape (OverlapPoint, ClosestPoint and Distance of its PurrRigidbody2D,
    // its Collider2D and Physics2D), each where it is, of the box, the body and the others it finds there. What each
    // says is kept, the points from the body's position, for plain C# to read. Its twin that UnityOnlyPhysics keeps
    // Unity's asks the same in plain C# (Probing2D).
    public class Prober2D : SimulatedIdentity
    {
        public int ticks;
        public bool onEdge, outBy5mm, bodyHasKnob, boxHasKnob, floorValid, overlapped;
        public Vector2 above, nearKnob, below, floorNormal, floorPointA, floorPointB, ballNormal, overNormal, overPointA, overPointB;
        public float floorDistance, bodyToBall, boxToBall, overDistance;

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            if (ticks != 3)
                return;
            var rb = GetComponent<PurrRigidbody2D>();
            var box = GetComponent<Collider2D>();
            var p = rb.position;
            var floor = Physics2D.OverlapPoint(p + new Vector2(0, -3.5f));
            var ball = Physics2D.OverlapPoint(p + new Vector2(5, 0));
            var over = Physics2D.OverlapPoint(p + new Vector2(-0.8f, 0));
            onEdge = box.OverlapPoint(p + new Vector2(0.5f, 0));
            outBy5mm = box.OverlapPoint(p + new Vector2(0.505f, 0));
            bodyHasKnob = rb.OverlapPoint(p + new Vector2(2, 0));
            boxHasKnob = box.OverlapPoint(p + new Vector2(2, 0));
            above = box.ClosestPoint(p + new Vector2(0, 2)) - p;
            nearKnob = rb.ClosestPoint(p + new Vector2(2, 0.9f)) - p;
            below = Physics2D.ClosestPoint(p + new Vector2(0, -2), box) - p;
            var toFloor = box.Distance(floor);
            floorDistance = toFloor.distance;
            floorNormal = toFloor.normal;
            floorPointA = toFloor.pointA - p;
            floorPointB = toFloor.pointB - p;
            floorValid = toFloor.isValid;
            var toBall = rb.Distance(ball);
            bodyToBall = toBall.distance;
            ballNormal = toBall.normal;
            boxToBall = Physics2D.Distance(box, ball).distance;
            var into = box.Distance(over);
            overDistance = into.distance;
            overNormal = into.normal;
            overPointA = into.pointA - p;
            overPointB = into.pointB - p;
            overlapped = into.isOverlapped;
        }
    }
}
