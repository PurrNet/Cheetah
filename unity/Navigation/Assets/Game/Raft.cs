using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Ground made in code, which goes where its object does: an agent on it is taken along
public class Raft : SimulatedIdentity
{
    public float rises;

    [On<Events.Spawned>]
    void Lay() => Navigation.SetGround(this, new Navigation.NavMesh
    {
        vertices = new List<Vector3> { new Vector3(-6, 0, -3), new Vector3(-6, 0, 3), new Vector3(6, 0, 3), new Vector3(6, 0, -3) },
        indices = new List<int> { 0, 1, 2, 0, 2, 3 },
    });

    [Simulate]
    void Rise() => transform.position += Vector3.up * rises * Match.deltaTime;
}
