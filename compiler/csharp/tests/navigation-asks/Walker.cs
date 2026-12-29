using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;

// Its own, and those of the classes that extend it
public abstract class Walker : SimulatedIdentity
{
    public Vector3 goal;

    public void Walk()
    {
        var corners = new List<Vector3>();
        Navigation.FindPath(transform.position, goal, corners);
        if (corners.Count > 1)
            goal = corners[1];
    }
}
