// One who asks for a way and walks none of it: it leads over the ladder, where the ladder is one that they may take.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Scout : SimulatedIdentity
{
    public Vector3 post;
    public int areas = -1;
    public Navigation.PathStatus found;
    public List<Vector3> corners = new List<Vector3>();
    public bool stopped;
    public Vector3 stop;

    [Simulate]
    void Asks()
    {
        found = Navigation.FindPath(transform.position, post, areas, corners);
        stopped = Navigation.Raycast(transform.position, post, areas, out stop);
    }
}
