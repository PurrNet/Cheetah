using PurrNet.Cheetah;
using UnityEngine;

// identity-waypoints' Creep with [On<Events.Spawned>] and [Simulate] void OnTick() (spelling.txt: the same game)
public class Creep : SimulatedIdentity
{
    public float speed = 4f;
    public int waypointIndex;
    public float travelled;
    public bool done;
    Transform target;

    [On<Events.Spawned>]
    public void OnSpawned()
    {
        target = Waypoints.points[0];
    }

    [Simulate]
    public void OnTick()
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
