using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// An enemy as Unity's tutorials write one: its NavMeshAgent sent after a target, its path read, and attacks when near.
// Ported, with nothing left: the match's PurrNavMeshAgent has the same members.
[RequireComponent(typeof(PurrNavMeshAgent))]
public class Enemy : SimulatedIdentity
{
    public Transform target;
    public PurrNavMeshAgent mount;
    [SerializeField] List<PurrNavMeshAgent> pack;
    public int hits, corners;
    public bool lost;
    PurrNavMeshAgent agent;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        agent = GetComponent<PurrNavMeshAgent>();
        agent.stoppingDistance = 1;
        agent.avoidancePriority = 10;
        agent.autoRepath = false;
        agent.obstacleAvoidanceType = ObstacleAvoidanceType.LowQualityObstacleAvoidance;
    }

    [Simulate]
    void OnTick()
    {
        if (!agent.hasPath || agent.isPathStale) agent.SetDestination(target.position);
        if (!agent.pathPending && agent.remainingDistance < 1.5f) hits++;
        lost = agent.pathStatus != Navigation.PathStatus.Complete || agent.pathStatus == Navigation.PathStatus.Invalid;
        corners = agent.corners.Length;
        if (mount != null) mount.isStopped = lost;
        foreach (var other in pack) other.speed = agent.speed;
    }
}
