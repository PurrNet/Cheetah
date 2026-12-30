// Depths, from (25, 3): two walls on one layer, as a loop's two halves are, the far one's face at x 27.5 and its object at
// z 2, the near one's at x 29.5 and z 0 (scenery with no Transform, whose z is 0). `minDepth` and `maxDepth` pick by the
// z of the collider's object, both ends included, and swapped where they are the wrong way round, as Unity's are.

using PurrNet.Cheetah;
using UnityEngine;

public class Looper2D : SimulatedIdentity
{
    public float every, near, far, only, swapped, line, circle;
    public int both, nearHits, overlaps, nearOverlaps;
    public bool none, farPoint, nearPoint;

    [Simulate]
    void Loop()
    {
        const int layer = 1;
        Vector2 at = transform.position;
        float side = 0.5f;
        every = Physics2D.Raycast(at, Vector2.right, 10f, layer).distance; // 2.5: the far wall is met first
        near = Physics2D.Raycast(at, Vector2.right, 10f, layer, -side, side).distance; // 4.5: past the far one, to the near one
        far = Physics2D.Raycast(at, Vector2.right, 10f, layer, side).distance; // 2.5: from `minDepth` on
        only = Physics2D.Raycast(at, Vector2.right, 10f, layer, 2, 2).distance; // 2.5: both ends included
        swapped = Physics2D.Raycast(at, Vector2.right, 10f, layer, side, -side).distance; // 4.5
        none = !Physics2D.Raycast(at, Vector2.right, 10f, layer, 3);
        line = Physics2D.Linecast(at, new Vector2(35, 3), layer, -side, side).distance; // 4.5
        circle = Physics2D.CircleCast(at, 0.5f, Vector2.right, 10f, layer, -side, side).distance; // 4
        both = Physics2D.RaycastAll(at, Vector2.right, 10f, layer, 0, 2).Length; // 2
        nearHits = Physics2D.RaycastAll(at, Vector2.right, 10f, layer, 0, 1).Length; // 1
        overlaps = Physics2D.OverlapBoxAll(new Vector2(29, 3), new Vector2(4, 1), 0, layer, -1).Length; // 2
        nearOverlaps = Physics2D.OverlapBoxAll(new Vector2(29, 3), new Vector2(4, 1), 0, layer, -1, 1).Length; // 1
        farPoint = Physics2D.OverlapPoint(new Vector2(28, 3), layer, side) != null;
        nearPoint = Physics2D.OverlapPoint(new Vector2(28, 3), layer, -side, side) != null; // the far wall alone is there
    }
}
