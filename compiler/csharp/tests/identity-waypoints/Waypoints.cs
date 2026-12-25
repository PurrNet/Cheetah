using PurrNet.Cheetah;
using UnityEngine;

// The corpus's TowerDefense/Waypoints.cs as `purr port` leaves it: the path is the object's children, empty objects
// with no script, kept in a static array as the object appears
public class Waypoints : SimulatedIdentity
{
    public static Transform[] points;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        points = new Transform[transform.childCount];
        for (int i = 0; i < points.Length; i++)
        {
            points[i] = transform.GetChild(i);
        }
    }

    public static float PathLength()
    {
        float length = 0f;
        for (int i = 1; i < points.Length; i++)
        {
            length += Vector3.Distance(points[i - 1].position, points[i].position);
        }
        return length;
    }

    void OnDrawGizmos()
    {
        Gizmos.color = Color.yellow;
        for (int i = 1; i < transform.childCount; i++)
        {
            Gizmos.DrawLine(transform.GetChild(i - 1).position, transform.GetChild(i).position);
        }
    }
}
