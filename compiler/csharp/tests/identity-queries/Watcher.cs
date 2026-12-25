// Triggers, from 3 meters over the trigger: met by a query that says nothing of them, as Unity's are with its default
// settings, and passed by with QueryTriggerInteraction.Ignore. Rays, their All forms and lines, an endless ray, a Ray's
// GetPoint, and a loop over what RaycastAll met.

using PurrNet.Cheetah;
using UnityEngine;

public class Watcher : SimulatedIdentity
{
    public float toTrigger, pastTrigger;
    public int all, allSolid, far;
    public bool line, lineSolid;
    public Vector3 end;

    [Simulate]
    void Watch()
    {
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit hit))
            toTrigger = hit.distance; // 0.75: the trigger's top
        if (Physics.Raycast(transform.position, Vector3.down, out RaycastHit solid, Mathf.Infinity, Physics.DefaultRaycastLayers, QueryTriggerInteraction.Ignore))
            pastTrigger = solid.distance; // 2.5: the floor's top
        all = Physics.RaycastAll(transform.position, Vector3.down, 10f).Length; // 2: the trigger and the floor
        allSolid = Physics.RaycastAll(transform.position, Vector3.down, 10f, -1, QueryTriggerInteraction.Ignore).Length; // 1
        line = Physics.Linecast(transform.position, transform.position + Vector3.down); // the trigger's top is on the way
        lineSolid = Physics.Linecast(transform.position, transform.position + Vector3.down, -1, QueryTriggerInteraction.Ignore);
        var down = new Ray(transform.position, Vector3.down * 4);
        end = down.GetPoint(2); // (-5, 1, 0): the direction is made one long
        far = 0;
        foreach (var each in Physics.RaycastAll(down, 10f))
            if (each.collider != null && each.distance > 1)
                far += 1; // the floor
    }
}
