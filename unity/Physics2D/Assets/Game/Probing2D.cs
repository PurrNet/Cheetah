using UnityEngine;

namespace Yard2D
{
    // Prober2D's twin, on a box UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, asking the same on the same
    // fixed step through Unity's own Rigidbody2D, Collider2D and Physics2D.
    public class Probing2D : MonoBehaviour
    {
        public int steps;
        public bool onEdge, outBy5mm, bodyHasKnob, boxHasKnob, floorValid, overlapped;
        public Vector2 above, nearKnob, below, floorNormal, floorPointA, floorPointB, ballNormal, overNormal, overPointA, overPointB;
        public float floorDistance, bodyToBall, boxToBall, overDistance;

        void FixedUpdate()
        {
            steps += 1;
            if (steps != 3)
                return;
            var rb = GetComponent<Rigidbody2D>();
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
