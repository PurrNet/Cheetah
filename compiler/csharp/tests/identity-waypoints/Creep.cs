using PurrNet.Cheetah;
using UnityEngine;

// The corpus's Creep, its walk along the path: each creep goes to the next waypoint and on
public class Creep : SimulatedIdentity
{
    public float speed = 4f;
    public int waypointIndex;
    public float travelled;
    public bool done;
    Transform target;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        target = Waypoints.points[0];
    }

    [Simulate] public void OnTick()
    {
        if (done) return;
        Vector3 dir = target.position - transform.position; // expect: PCS0902 PCS0938
        float step = speed * Match.deltaTime;
        transform.Translate(dir.normalized * step, Space.World); // expect: PCS0900
        travelled += step;
        if (Vector3.Distance(transform.position, target.position) <= 0.2f) // expect: PCS0902
            GetNextWaypoint();
    }

    void GetNextWaypoint()
    {
        if (waypointIndex >= Waypoints.points.Length - 1)
        {
            done = true;
            return;
        }
        waypointIndex++;
        target = Waypoints.points[waypointIndex];
    }
}
