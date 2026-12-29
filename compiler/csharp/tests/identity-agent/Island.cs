// Ground code makes and gives an object of its own: it goes up and down with the object, and away when it's told to.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Island : SimulatedIdentity
{
    public float drift;
    public bool sinks;

    [On<Events.Spawned>]
    void Lays() => Navigation.SetGround(this, new Navigation.NavMesh
    {
        vertices = new List<Vector3> { new Vector3(0, 0, 0), new Vector3(0, 0, 2), new Vector3(10, 0, 2), new Vector3(10, 0, 0), new Vector3(8, 0, 2), new Vector3(8, 0, 10), new Vector3(10, 0, 10) },
        indices = new List<int> { 0, 1, 4, 0, 4, 3, 3, 4, 2, 4, 5, 6, 4, 6, 2 },
    });

    [Simulate]
    void Drifts()
    {
        transform.position += Vector3.up * drift * Match.deltaTime;
        if (!sinks)
            return;
        sinks = false;
        Navigation.SetGround(entity, new Navigation.NavMesh());
    }
}
