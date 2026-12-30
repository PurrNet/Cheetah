using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// Sends its PurrNavMeshAgent to one place after the other, as a game's enemy patrols, and keeps when it got to each and
// where it was in every tick, which the tests hold against Unity's own NavMeshAgent on the same NavMesh
public class Walker : SimulatedIdentity
{
    public List<Vector3> goals = new List<Vector3>();
    public int at; // The goal it's on its way to
    public List<float> arrived = new List<float>();
    public List<Vector3> trail = new List<Vector3>();
    public List<int> legs = new List<int>(); // Which goal it was on its way to, in every tick

    PurrNavMeshAgent agent;

    [On<Events.EarlySpawned>]
    void Setup() => agent = GetComponent<PurrNavMeshAgent>();

    [Simulate]
    void Walk()
    {
        if (at >= goals.Count) return;
        agent.SetDestination(goals[at]);
        trail.Add(transform.position);
        legs.Add(at);
        if (agent.remainingDistance > 0.1f) return;
        arrived.Add((float)Match.time);
        at++;
        if (at < goals.Count) return;
        // It's there, and steps aside for everyone
        agent.avoidancePriority = 99;
        agent.obstacleAvoidanceType = ObstacleAvoidanceType.LowQualityObstacleAvoidance;
    }
}
