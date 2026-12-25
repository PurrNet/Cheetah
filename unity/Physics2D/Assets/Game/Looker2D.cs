using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Looks about the shelf each tick with Unity's Physics2D, in simulated code: the simulation's 2D physics answers,
    // the same on every machine. The shelf is on Default and
    // the ledge over it on Ledge, 8, which the project's Physics 2D Layer Collision Matrix keeps from Default; a gate
    // beside them is a trigger, and a wall past it solid (Assets/Editor/Setup.cs). What each query found is kept in
    // fields, for plain C# to hold against Unity's own Physics2D asked the same way.
    public class Looker2D : SimulatedIdentity
    {
        public LayerMask shelf; // Default alone, as the Inspector has it

        // A ray down of every layer Unity's default asks (the ledge, then the shelf under it), and what it met
        public bool down;
        public float downDistance, downFraction;
        public Vector2 downPoint, downNormal, downCentroid, downAt;
        public int downLayer = -2;
        // ...of the shelf's mask, which passes the ledge by, and of the ledge's alone, by its name
        public float pastLedge, ledgeOnly;
        // A ray that starts in the ledge
        public bool inside;
        public float insideFraction;
        public Vector2 insidePoint, insideNormal;
        // Shapes cast toward the gate: a circle, a box, a box turned, a capsule standing and one lying
        public float circle, box, turned, standing, lying;
        public Vector2 circleCentroid, circleNormal, circlePoint, boxPoint;
        public int sweptAll;
        // A box cast down onto the shelf's end, half over it, as a ground check is: where it met
        public Vector2 edgePoint;
        // Overlaps
        public int around, aroundShelf, area, turnedBox, capsule;
        public bool atGate, atNothing;
        // Layers
        public int ledgeLayer = -2, mine = -2, ledgeRow;
        public bool passes;

        [Simulate]
        void Look()
        {
            Vector2 at = transform.position;
            var hit = Physics2D.Raycast(at, Vector2.down, 10f);
            down = hit;
            if (hit)
            {
                downDistance = hit.distance;
                downFraction = hit.fraction;
                downPoint = hit.point;
                downNormal = hit.normal;
                downCentroid = hit.centroid;
                downAt = hit.transform.position;
                downLayer = hit.collider.gameObject.layer;
            }
            pastLedge = Physics2D.Raycast(at, Vector2.down, 10f, shelf).distance;
            ledgeOnly = Physics2D.Raycast(at, Vector2.down, 10f, LayerMask.GetMask("Ledge")).distance;
            var start = Physics2D.Raycast(new Vector2(40, 2), Vector2.right, 3f);
            inside = start;
            insideFraction = start.fraction;
            insidePoint = start.point;
            insideNormal = start.normal;

            var round = Physics2D.CircleCast(at, 0.5f, Vector2.right, 10f);
            circle = round.distance;
            circleCentroid = round.centroid;
            circleNormal = round.normal;
            circlePoint = round.point;
            var square = Physics2D.BoxCast(at, new Vector2(1, 1), 0, Vector2.right, 10f);
            box = square.distance;
            boxPoint = square.point;
            turned = Physics2D.BoxCast(at, new Vector2(1, 1), 45, Vector2.right, 10f).distance;
            standing = Physics2D.CapsuleCast(at, new Vector2(1, 2), CapsuleDirection2D.Vertical, 0, Vector2.right, 10f).distance;
            lying = Physics2D.CapsuleCast(at, new Vector2(2, 1), CapsuleDirection2D.Horizontal, 0, Vector2.right, 10f).distance;
            sweptAll = Physics2D.CircleCastAll(at, 0.25f, Vector2.right, 10f).Length;
            edgePoint = Physics2D.BoxCast(new Vector2(41.8f, 3), new Vector2(1, 1), 0, Vector2.down, 10f).point;

            around = Physics2D.OverlapCircleAll(new Vector2(40, 1), 1f).Length;
            aroundShelf = Physics2D.OverlapCircleAll(new Vector2(40, 1), 1f, shelf).Length;
            area = Physics2D.OverlapAreaAll(new Vector2(39, 0), new Vector2(41, 3)).Length;
            turnedBox = Physics2D.OverlapBoxAll(new Vector2(40, 0), new Vector2(1, 1), 30).Length;
            capsule = Physics2D.OverlapCapsuleAll(new Vector2(48, 6), new Vector2(0.5f, 1), CapsuleDirection2D.Vertical, 0).Length;
            atGate = Physics2D.OverlapPoint(new Vector2(44, 6)) != null;
            atNothing = Physics2D.OverlapPoint(new Vector2(40, 4)) == null;

            ledgeLayer = LayerMask.NameToLayer("Ledge");
            mine = gameObject.layer;
            passes = Physics2D.GetIgnoreLayerCollision(0, ledgeLayer);
            ledgeRow = Physics2D.GetLayerCollisionMask(ledgeLayer);
        }
    }
}
