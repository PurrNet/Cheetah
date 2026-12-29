// What a PurrNavMeshAgent's code can't say in simulated code, each with what to write.

using PurrNet.Cheetah;
using UnityEngine;

public class Wrong : SimulatedIdentity
{
    public PurrNavMeshAgent agent;
    public GameObject prefab;
    public Vector3 goal;
    public float far;

    [Simulate]
    void Made()
    {
        var made = new PurrNavMeshAgent(); // expect: PCS0533
    }

    // One whose object comes as the tick ends is set and sent on the lines right after the Instantiate, and nothing more
    [Simulate]
    void TooSoon()
    {
        var made = Instantiate(prefab).GetComponent<PurrNavMeshAgent>();
        made.speed = 5;
        made.Warp(goal); // expect: PCS0524
        far = made.remainingDistance; // expect: PCS0524
    }

    [Simulate]
    void WorkedOut()
    {
        var made = Instantiate(prefab);
        made.GetComponent<PurrNavMeshAgent>().speed = Fast(2); // expect: PCS0524
        agent = Instantiate(prefab).GetComponent<PurrNavMeshAgent>();
        if (agent.SetDestination(goal)) far = 1; // expect: PCS0524
    }

    static float Fast(float by) => by * 2;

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
}
