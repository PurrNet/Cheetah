// The casts, from (0, 3) toward the wall, whose face is at x 9.5: a circle, a box, a box turned 45 degrees, a capsule
// standing and one lying, and the All of a thin circle along y 2, which meets the trigger and the wall. Box2D stops a
// cast within its linear slop of a face (5 mm), short of it for a box, past it for a round shape. The wall is
// scenery with no Transform, as the build leaves a static collider alone: what met it reads its body's place.

using PurrNet.Cheetah;
using UnityEngine;

public class Sweeper2D : SimulatedIdentity
{
    public float circle, box, turned, standing, lying;
    public int hits;
    public Vector2 circleCentroid, boxNormal, wallAt, wallUp;

    [Simulate]
    void Sweep()
    {
        Vector2 at = transform.position;
        var round = Physics2D.CircleCast(at, 0.5f, Vector2.right, 20f);
        circle = round.distance; // 9: its edge at the wall's face
        circleCentroid = round.centroid; // (9, 3)
        var square = Physics2D.BoxCast(at, new Vector2(1, 1), 0, Vector2.right, 20f);
        box = square.distance; // 9
        boxNormal = square.normal; // (-1, 0)
        wallAt = square.transform.position; // (10, 3), its body's place // expect: PCS0938
        wallUp = square.collider.transform.up; // (0, 1) // expect: PCS0938
        turned = Physics2D.BoxCast(at, new Vector2(1, 1), 45, Vector2.right, 20f).distance; // 8.7929: its corner 0.7071 ahead
        standing = Physics2D.CapsuleCast(at, new Vector2(1, 2), CapsuleDirection2D.Vertical, 0, Vector2.right, 20f).distance; // 9
        lying = Physics2D.CapsuleCast(at, new Vector2(2, 1), CapsuleDirection2D.Horizontal, 0, Vector2.right, 20f).distance; // 8.5
        hits = Physics2D.CircleCastAll(new Vector2(-10, 2), 0.1f, Vector2.right, 30f).Length; // 2: the trigger and the wall
    }
}
