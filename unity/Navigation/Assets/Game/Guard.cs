using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Someone whose way leads through a doorway, sent by a command. With Auto Repath off it walks the path it has, until its own
// code sends it again
public class Guard : SimulatedIdentity
{
    public Vector3 goal;
    public bool looks;
    public List<Vector3> trail = new List<Vector3>();

    PurrNavMeshAgent agent;

    [On<Events.EarlySpawned>]
    void Setup() => agent = GetComponent<PurrNavMeshAgent>();

    [Command]
    public void Go([Sender] PlayerID sender = default) => agent.SetDestination(goal);

    [Simulate]
    void Walk()
    {
        if (looks && agent.isPathStale) agent.SetDestination(goal);
        trail.Add(transform.position);
    }
}
