// The overlaps, from (5, 1), the ledge's middle: of every layer by Unity's default, of the ledge's layer alone, an area
// over the trigger, a capsule in the wall, a box turned in the floor, the first collider at a point and none where
// nothing is. A Collider2D an overlap gives is the entity whose collider it is, as a hit's is. What `?.` reads of one is
// nothing where no collider was found.

using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public class Counter2D : SimulatedIdentity
{
    public int top, wide, layered, area, capsule, box, targets, hits, none;
    public bool hasPoint, nothing, isTarget, there, elsewhere;

    [Simulate]
    void Count()
    {
        Vector2 at = transform.position;
        top = Physics2D.OverlapCircleAll(at + new Vector2(0, 0.5f), 0.25f).Length; // 1: the ledge's top
        wide = Physics2D.OverlapCircleAll(at, 6f).Length; // 3: the floor, the ledge and the wall
        layered = Physics2D.OverlapCircleAll(at, 6f, 1 << 8).Length; // 1: the ledge
        area = Physics2D.OverlapAreaAll(new Vector2(-6, 1.8f), new Vector2(6, 3)).Length; // 1: the trigger
        capsule = Physics2D.OverlapCapsuleAll(new Vector2(10, 3), new Vector2(0.5f, 1), CapsuleDirection2D.Vertical, 0).Length; // 1: the wall
        box = Physics2D.OverlapBoxAll(new Vector2(0, 0), new Vector2(1, 0.5f), 30).Length; // 1: the floor
        hasPoint = Physics2D.OverlapPoint(at) != null; // the ledge
        nothing = Physics2D.OverlapPoint(new Vector2(0, 3)) == null;
        var found = Physics2D.OverlapCircle(at, 0.1f);
        isTarget = found != null && found.GetComponent<Target2D>() != null;
        targets = Physics2D.OverlapCircleAll(at, 6f).Count(c => c.GetComponent<Target2D>() != null); // 1: the ledge
        there = Physics2D.OverlapPoint(at)?.transform == found.transform;
        elsewhere = Physics2D.OverlapPoint(new Vector2(0, 3))?.transform == found.transform; // false: nothing is there
        hits = Physics2D.OverlapPoint(at)?.GetComponent<Target2D>()?.hits ?? -1; // as many as the Grounder's rays met
        none = Physics2D.OverlapPoint(new Vector2(0, 3))?.GetComponent<Target2D>()?.hits ?? -1; // -1
    }
}
