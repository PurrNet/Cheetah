using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // ContactFilter2D, asked on the fifth tick, before Setter2D sets layers 9 and Default apart on its tenth (the match's
    // matrix, and its twin Unity's). Kind 0, a crate at rest on a floor with a wall on layer 9 against its
    // right side and water on layer 4 over its left: the ground check of Unity's tutorials with the filter the Inspector
    // gives (`ground`, the normal between 45 and 135 degrees), the wall's normal, the water by its layer and as a trigger,
    // the points and the colliders a filter keeps. Kind 1, a kinematic box: the kinematic controller's cast of Unity's
    // tutorials, its filter the layers its own meets (Physics2D.GetLayerCollisionMask), past a trigger and walls on
    // layers 2, 9 and Ledge (8, which Default passes by), by triggers, by layer and by the hits' normals. The tests hold
    // each to what Unity's own answers beside it (Sifting2D).
    public class Sifter2D : SimulatedIdentity
    {
        public int kind, ticks;
        public bool grounded, walled, roofed, wet, dry, onNine, wetUp, floorGround, wallGround, statics;
        public int groundPoints, allPoints, allColliders, solidColliders, floorPoints;
        public bool groundFilters, everythingFilters, upKept, downKept, angleKept;
        public int angles;
        public int everything, solids, nines, rightward, leftward, rays, tutorial;
        public int overlapAll, overlapList, overlapSolid, overlapNine, overlapOne, bodyOverlap, physicsOverlap;
        public float nineDistance;
        public ContactFilter2D ground;
        ContactFilter2D movement;
        RaycastHit2D[] hitBuffer = new RaycastHit2D[16];

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            if (ticks != 5)
                return;
            var rb = GetComponent<PurrRigidbody2D>();
            var own = GetComponent<Collider2D>();
            if (kind == 0)
            {
                grounded = rb.IsTouching(ground);
                var wall = new ContactFilter2D();
                wall.SetNormalAngle(135, 225);
                walled = rb.IsTouching(wall);
                var roof = new ContactFilter2D();
                roof.SetNormalAngle(-135, -45);
                roofed = rb.IsTouching(roof);
                wet = rb.IsTouching(new ContactFilter2D { useTriggers = true, useLayerMask = true, layerMask = 1 << 4 });
                dry = rb.IsTouching(new ContactFilter2D { useLayerMask = true, layerMask = 1 << 4 });
                var nine = new ContactFilter2D();
                nine.SetLayerMask(1 << 9);
                onNine = rb.IsTouching(nine);
                var wetAbove = new ContactFilter2D { useTriggers = true };
                wetAbove.SetLayerMask(1 << 4);
                wetAbove.SetNormalAngle(45, 135);
                wetUp = rb.IsTouching(wetAbove);
                var points = new ContactPoint2D[8];
                groundPoints = rb.GetContacts(ground, points);
#pragma warning disable CS0618 // Unity 6000.6 names a property, ContactFilter2D.noFilter, which the editors before it don't have
                var all = new ContactFilter2D().NoFilter();
#pragma warning restore CS0618
                allPoints = rb.GetContacts(all, points);
                var colliders = new List<Collider2D>();
                allColliders = rb.GetContacts(all, colliders);
                var touched = new Collider2D[8];
                solidColliders = own.GetContacts(new ContactFilter2D(), touched);
                var floor = Physics2D.OverlapPoint(rb.position + new Vector2(3, -1));
                var wallCollider = Physics2D.OverlapPoint(rb.position + new Vector2(1, 1));
                floorGround = own.IsTouching(floor, ground);
                wallGround = own.IsTouching(wallCollider, ground);
                statics = Physics2D.IsTouching(own, wall);
                floorPoints = Physics2D.GetContacts(own, floor, ground, points);
                // What overlaps the crate where it is: the floor, the wall and the water; two with no trigger, the wall on 9;
                // none of the body's own colliders
                overlapAll = own.Overlap(all, colliders);
                overlapList = own.Overlap(colliders);
                overlapSolid = own.Overlap(new ContactFilter2D(), colliders);
                overlapNine = own.Overlap(nine, colliders);
                var one = new Collider2D[1];
                overlapOne = own.Overlap(all, one);
                bodyOverlap = rb.Overlap(new ContactFilter2D(), colliders);
                physicsOverlap = Physics2D.OverlapCollider(own, all, colliders);
                groundFilters = ground.isFiltering;
                everythingFilters = all.isFiltering;
                upKept = !ground.IsFilteringNormalAngle(Vector2.up);
                downKept = !ground.IsFilteringNormalAngle(Vector2.down);
                angleKept = !ground.IsFilteringNormalAngle(100f);
                var round = new ContactFilter2D { useNormalAngle = true, minNormalAngle = 315, maxNormalAngle = 45 };
                for (int i = 0; i < 12; i++)
                {
                    float turned = (7 + 30 * i) * Mathf.Deg2Rad;
                    if (!round.IsFilteringNormalAngle(new Vector2(Mathf.Cos(turned), Mathf.Sin(turned))))
                        angles |= 1 << i;
                }
            }
            else
            {
#pragma warning disable CS0618
                everything = rb.Cast(Vector2.left, new ContactFilter2D().NoFilter(), hitBuffer, 10);
#pragma warning restore CS0618
                movement.useTriggers = false;
                movement.SetLayerMask(Physics2D.GetLayerCollisionMask(gameObject.layer));
                movement.useLayerMask = true;
                tutorial = rb.Cast(Vector2.left, movement, hitBuffer, 10);
                movement = new ContactFilter2D();
                solids = rb.Cast(Vector2.left, movement, hitBuffer, 10);
                movement.SetLayerMask(1 << 9);
                nines = rb.Cast(Vector2.left, movement, hitBuffer, 10);
                nineDistance = hitBuffer[0].distance;
                movement.ClearLayerMask();
                movement.SetNormalAngle(-45, 45);
                rightward = rb.Cast(Vector2.left, movement, hitBuffer, 10);
                movement.useOutsideNormalAngle = true;
                leftward = rb.Cast(Vector2.left, movement, hitBuffer, 10);
                movement.ClearNormalAngle();
                rays = own.Raycast(Vector2.left, movement, hitBuffer, 10);
            }
        }
    }
}
