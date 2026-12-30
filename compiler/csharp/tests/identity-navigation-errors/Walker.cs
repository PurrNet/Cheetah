// Unity's own navigation in simulated code: a NavMeshAgent's place is taken by the package's PurrNavMeshAgent, and the NavMesh
// baked in the editor is asked by Navigation's own calls. Each use is refused in words that say what works, which the bake's
// hint on a NavMeshAgent says too.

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

    // How all of Unity's agents work, which isn't the match's to change
    [Simulate]
    void Works()
    {
        NavMesh.avoidancePredictionTime = 3f; // expect: PCS0510
        NavMesh.pathfindingIterationsPerFrame = 500; // expect: PCS0510
    }

    // The agent moved from this machine's code: each machine would move its own copy
    [Simulate]
    void Shown()
    {
        goal = target.position;
        View(() => GetComponent<NavMeshAgent>().SetDestination(goal)); // expect: PCS0543
    }
}
