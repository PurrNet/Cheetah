using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // Changes the colliders of other objects, as its twin UnityShutter2D does Unity's (Assets/Editor/SwitchesSetup2D.cs): on
    // its 5th tick it turns on a tilemap's that is off in the Inspector, on its 50th it asks about the
    // second collider of its wall, a polygon of several pieces, and the tilemap's, on its 60th it turns off the second
    // collider of its wall alone, and on its 100th it makes the wall's first a trigger, moves a child
    // object's down a meter and turns a platform of two colliders over.
    public class Shutter2D : SimulatedIdentity
    {
        public GameObject wall;
        public PolygonCollider2D second;
        public BoxCollider2D knob;
        public Collider2D tiles;
        public PlatformEffector2D ledge;
        public int ticks;
        public int found;
        public bool shut;
        // What each question about its wall's second, on the 50th step, met: a collider of several pieces once
        public int rays, lines, circles, boxes, around, inBox, ofSecond, swept, tileRays, tilesAround;
        public float apart;
        public Vector2 closest;
        public bool touching, holds;

        [Simulate]
        void Tick()
        {
            ticks += 1;
            if (ticks == 5)
                tiles.enabled = true;
            if (ticks == 50)
                Ask();
            if (ticks == 60)
            {
                second.enabled = false;
                foreach (var each in wall.GetComponentsInChildren<Collider2D>())
                    if (each.enabled) found += 1;
            }
            if (ticks == 100)
            {
                wall.GetComponent<BoxCollider2D>().isTrigger = true;
                knob.offset = knob.offset - new Vector2(0, 1);
                ledge.rotationalOffset += 180;
            }
            shut = second.enabled;
        }

        // The second's a cup whose crate is at rest in it, asked across both its walls; and the tilemap's three tiles
        void Ask()
        {
            var at = (Vector2)wall.transform.position + new Vector2(3, 0);
            var from = at + new Vector2(-1.25f, 0.75f);
            var hits = Physics2D.RaycastAll(from, Vector2.right, 2.5f);
            rays = hits.Length;
            Collider2D crate = second;
            foreach (var hit in hits)
            {
                if (hit.collider == second) ofSecond += 1;
                else crate = hit.collider;
            }
            touching = second.IsTouching(crate);
            lines = Physics2D.LinecastAll(from, from + new Vector2(2.5f, 0)).Length;
            circles = Physics2D.CircleCastAll(from, 0.1f, Vector2.right, 2.5f).Length;
            boxes = Physics2D.BoxCastAll(from, new Vector2(0.2f, 0.2f), 0, Vector2.right, 2.5f).Length;
            around = Physics2D.OverlapCircleAll(at, 1.2f).Length;
            inBox = Physics2D.OverlapBoxAll(at + new Vector2(0, 0.25f), new Vector2(2, 1), 0).Length;
            tileRays = Physics2D.RaycastAll(at + new Vector2(4.5f, 0.5f), Vector2.right, 4).Length;
            tilesAround = Physics2D.OverlapBoxAll(at + new Vector2(6.5f, 0.5f), new Vector2(3, 0.5f), 0).Length;
            var met = new RaycastHit2D[8];
            var count = second.Cast(Vector2.right, met, 1);
            for (var i = 0; i < count; i++)
                if (met[i].collider == crate) swept += 1;
            closest = second.ClosestPoint(at + new Vector2(3, 0)) - at;
            apart = second.Distance(knob).distance;
            holds = second.OverlapPoint(at + new Vector2(0.8f, 0.75f));
        }
    }
}
