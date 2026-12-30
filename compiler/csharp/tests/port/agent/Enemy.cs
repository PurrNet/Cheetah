using System.Collections.Generic;
using UnityEngine;
using UnityEngine.AI;

// An enemy as Unity's tutorials write one: its NavMeshAgent sent after a target, its path read, and attacks when near.
// Ported, with nothing left: the match's PurrNavMeshAgent has the same members.
[RequireComponent(typeof(NavMeshAgent))]
public class Enemy : MonoBehaviour
{
    public Transform target;
    public NavMeshAgent mount;
    [SerializeField] List<NavMeshAgent> pack;
    public int hits, corners;
    public bool lost;
    NavMeshAgent agent;

    void Awake()
    {
        agent = GetComponent<NavMeshAgent>();
        agent.stoppingDistance = 1;
        agent.avoidancePriority = 10;
        agent.autoRepath = false;
        agent.obstacleAvoidanceType = ObstacleAvoidanceType.LowQualityObstacleAvoidance;
    }

    void Update()
    {
        if (!agent.hasPath || agent.isPathStale) agent.SetDestination(target.position);
        if (!agent.pathPending && agent.remainingDistance < 1.5f) hits++;
        lost = agent.pathStatus != UnityEngine.AI.NavMeshPathStatus.PathComplete || agent.path.status == NavMeshPathStatus.PathInvalid;
        corners = agent.path.corners.Length;
        if (mount != null) mount.isStopped = lost;
        foreach (var other in pack) other.speed = agent.speed;
    }
}
