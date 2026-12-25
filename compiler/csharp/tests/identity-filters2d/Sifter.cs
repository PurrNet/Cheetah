// Unity's ContactFilter2D, asked on the tenth tick, of the world the ninth's step left. Kind 0, a crate at rest on a
// floor with a wall on layer 9 against its right side and water on layer 4 over its left: the ground check of Unity's
// tutorials (`rb.IsTouching(ground)`, the normal between 45 and 135 degrees), the wall's normal, the water by its layer
// and as a trigger, the points and the colliders a filter keeps. Kind 1, a kinematic box: the cast of the kinematic
// controller of Unity's tutorials (`rb.Cast(move, filter, hits, distance)`) past a trigger and walls on layers 2 and 9,
// by triggers, by layer and by the hits' normals. What a filter keeps is what Unity's keeps (measured on 6000.0.85f2)

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Sifter : SimulatedIdentity
{
    public int kind, ticks;
    public bool grounded, walled, roofed, wet, dry, onNine, wetUp, floorGround, wallGround, statics;
    public int groundPoints, allPoints, allColliders, solidColliders, floorPoints;
    public bool groundFilters, everythingFilters, upKept, downKept, angleKept;
    public int angles;
    public int everything, solids, nines, rightward, leftward, rays;
    public int overlapAll, overlapList, overlapSolid, overlapNine, overlapOne, bodyOverlap, physicsOverlap;
    public float nineDistance;
    public ContactFilter2D ground;
    ContactFilter2D movement;
    RaycastHit2D[] hitBuffer = new RaycastHit2D[16];

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 10)
            return;
        var rb = GetComponent<PurrRigidbody2D>();
        var own = GetComponent<Collider2D>();
        if (kind == 0)
        {
            ground.SetNormalAngle(45, 135);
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
            var all = new ContactFilter2D().NoFilter();
            allPoints = rb.GetContacts(all, points);
            var colliders = new List<Collider2D>();
            allColliders = rb.GetContacts(all, colliders);
            var touched = new Collider2D[8];
            solidColliders = own.GetContacts(new ContactFilter2D(), touched);
            var floor = Physics2D.OverlapPoint(new Vector2(3, -0.5f));
            var wallCollider = Physics2D.OverlapPoint(new Vector2(1, 1.5f));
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
            // Each of 12 normals, 7 degrees and on by 30, that a filter between 315 and 45 the other way round keeps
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
            everything = rb.Cast(Vector2.left, new ContactFilter2D().NoFilter(), hitBuffer, 10);
            movement.useTriggers = false;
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
