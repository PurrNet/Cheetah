using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// One that sets what the match's agent hasn't. Written with a PurrNavMeshAgent it wouldn't compile, so its agent stays
// Unity's, and what's in the way is said at its line.
public class Guard : SimulatedIdentity
{
    public Transform post;
    NavMeshAgent agent;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        agent = GetComponent<NavMeshAgent>();
        agent.autoTraverseOffMeshLink = false;
    }

    [Simulate]
    void OnTick()
    {
        agent.SetDestination(post.position);
    }
}
