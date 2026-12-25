// Unity's navigation in simulated code: an agent in a match would be the match's, and navigation in a match isn't built
// yet. Each use is refused in words that say a View mustn't move it either, and what works
// today: the object moved by hand from a [Simulate] method, as the bake's hint on a NavMeshAgent says.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Walker : SimulatedIdentity
{
    NavMeshAgent agent;
    public Transform target;
    public int near;
    public Vector3 goal;

    // The agent kept, as Unity's tutorials keep it
    [On<Events.Spawned>]
    void Begin(Events.Spawned e)
    {
        agent = GetComponent<NavMeshAgent>(); // expect: PCS0510
    }

    // A chase: the destination each tick, the distance left, the agent's speed
    [Simulate]
    void Chase()
    {
        agent.SetDestination(target.position); // expect: PCS0108
        if (agent.remainingDistance < 1.5f) near++; // expect: PCS0510
        agent.destination = target.position; // expect: PCS0510
        agent.speed = 4f; // expect: PCS0510
    }

    // Paths alone: a place on the NavMesh, a path's corners
    [Simulate]
    void Find()
    {
        if (NavMesh.SamplePosition(transform.position, out NavMeshHit hit, 2f, NavMesh.AllAreas)) near = 1; // expect: PCS0108
        var path = new NavMeshPath(); // expect: PCS0300
        if (NavMesh.CalculatePath(transform.position, target.position, NavMesh.AllAreas, path)) near = 2; // expect: PCS0108
    }

    // An obstacle asked for
    [Simulate]
    void Blocked()
    {
        if (GetComponent<NavMeshObstacle>().carving) near = 3; // expect: PCS0510
    }

    // The agent moved from this machine's code: each machine would move its own copy
    [Simulate]
    void Shown()
    {
        goal = target.position;
        View(() => GetComponent<NavMeshAgent>().SetDestination(goal)); // expect: PCS0543
    }
}
