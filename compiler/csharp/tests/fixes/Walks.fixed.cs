using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// Unity's NavMeshAgent in simulated code (PCS0510 and what else is said of one): its fix makes the whole class's the
// match's PurrNavMeshAgent, with its path's statuses and corners.
public class Walks : SimulatedIdentity
{
    public Transform goal;
    public int turns;
    PurrNavMeshAgent agent; // The class's own

    [On<Events.EarlySpawned>]
    void Setup() => agent = GetComponent<PurrNavMeshAgent>();

    [Simulate]
    void Walk()
    {
        agent.destination = goal.position;
        if (agent.pathStatus == Navigation.PathStatus.Partial) turns = agent.corners.Length;
    }
}
