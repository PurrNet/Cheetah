// Two sent past each other on ground of their own. Each goes around the other, and where one matters more, it goes straight on
// and the other all the way around it.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Meeting : SimulatedIdentity
{
    public GameObject walkerPrefab;
    public int rank = 50;
    public bool starts;
    public PurrNavMeshAgent one, other;

    [On<Events.Spawned>]
    void Lays() => Navigation.SetGround(this, new Navigation.NavMesh
    {
        vertices = new List<Vector3> { new Vector3(0, 0, -3), new Vector3(0, 0, 3), new Vector3(12, 0, 3), new Vector3(12, 0, -3) },
        indices = new List<int> { 0, 1, 2, 0, 2, 3 },
    });

    [Simulate]
    void Starts()
    {
        if (!starts)
            return;
        starts = false;
        Vector3 here = transform.position, there = here + Vector3.right * 12;
        one = Instantiate(walkerPrefab, here, Quaternion.identity).GetComponent<PurrNavMeshAgent>();
        one.avoidancePriority = rank;
        one.SetDestination(there);
        other = Instantiate(walkerPrefab, there, Quaternion.identity).GetComponent<PurrNavMeshAgent>();
        other.SetDestination(here);
    }
}
