using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// Unity's NavMeshAgent in simulated code (PCS0510 and what else is said of one): its fix makes the whole class's the
// match's PurrNavMeshAgent, with its path's statuses and corners.
public class Walks : SimulatedIdentity
{
    public Transform goal;
    public int turns;
    NavMeshAgent agent; // The class's own

    [On<Events.EarlySpawned>]
    void Setup() => agent = GetComponent<NavMeshAgent>();

    [Simulate]
    void Walk()
    {
        agent.destination = goal.position;
        if (agent.pathStatus == NavMeshPathStatus.PathPartial) turns = agent.path.corners.Length;
    }
}
