// Triggers, from 3 meters over the trigger: met by every query, as Unity's are with its default settings
// (queriesHitTriggers). A ray that starts in the trigger meets it there, at no distance, its normal against the way
// (queriesStartInColliders). An endless ray, the All form, and a loop over what it met.

using PurrNet.Cheetah;
using UnityEngine;

public class Watcher2D : SimulatedIdentity
{
    public float toTrigger, inside;
    public int all, points, far;
    public bool startMet;
    public Vector2 startNormal, startPoint;

    [Simulate]
    void Watch()
    {
        Vector2 at = transform.position;
        var hit = Physics2D.Raycast(at, Vector2.down);
        if (hit)
            toTrigger = hit.distance; // 0.75: the trigger's top
        all = Physics2D.RaycastAll(at, Vector2.down, 10f).Length; // 2: the trigger and the floor
        var start = Physics2D.Raycast(new Vector2(-5, 2), Vector2.right, 3f);
        startMet = start;
        inside = start.fraction; // 0
        startNormal = start.normal; // (-1, 0)
        startPoint = start.point; // (-5, 2): where it starts
        points = Physics2D.OverlapPointAll(new Vector2(-5, 2)).Length; // 1: the trigger
        far = 0;
        foreach (var each in Physics2D.RaycastAll(at, Vector2.down))
            if (each.collider != null && each.distance > 1)
                far += 1; // the floor
    }
}
