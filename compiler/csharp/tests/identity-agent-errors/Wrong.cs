// What a PurrNavMeshAgent's code can't say in simulated code, each with what to write.

using PurrNet.Cheetah;
using UnityEngine;

public class Wrong : SimulatedIdentity
{
    public PurrNavMeshAgent agent;
    public Vector3 goal;
    public float far;

    [Simulate]
    void Made()
    {
        var made = new PurrNavMeshAgent(); // expect: PCS0533
    }

    // As it was at the start of the tick: what it was set to and how far it had to go, and no place on the ground of now
    [Simulate]
    void Before()
    {
        far = agent.Previous().remainingDistance;
        goal = agent.Previous().steeringTarget; // expect: PCS0515
        agent.Previous().SetDestination(goal); // expect: PCS0528
    }

    [Simulate]
    void InPlace()
    {
        if ((agent.destination = transform.position) == goal) far = 0; // expect: PCS0533
    }

    // What a machine shows reads the match's agent and changes nothing of it
    [View]
    void Shows(PurrNavMeshAgent mine)
    {
        mine.speed = 1; // expect: PCS0553
    }

    [View]
    void Sends(PurrNavMeshAgent mine)
    {
        bool went = mine.SetDestination(goal); // expect: PCS0553
    }

    // A prefab is held by the match's own agent, and not by Unity's
    public UnityEngine.AI.NavMeshAgent unitysPrefab;
    [Simulate]
    void Makes()
    {
        Instantiate(unitysPrefab); // expect: PCS0523
    }
}
