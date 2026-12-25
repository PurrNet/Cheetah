using PurrNet.Cheetah;
using UnityEngine;

// identity-waypoints' path, kept as the object appears: [On<Events.EarlySpawned>]
public class Waypoints : SimulatedIdentity
{
    public static Transform[] points;

    [On<Events.EarlySpawned>]
    public void OnEarlySpawned()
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
