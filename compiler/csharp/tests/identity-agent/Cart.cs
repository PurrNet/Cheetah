// One whose agent only says where to: its own code moves the object, and the agent goes along with it.

using PurrNet.Cheetah;
using UnityEngine;

public class Cart : SimulatedIdentity
{
    public Vector3 stop;
    public bool jumps;

    [On<Events.Spawned>]
    void Begin(PurrNavMeshAgent agent)
    {
        agent.updatePosition = false;
        agent.updateRotation = false;
        agent.destination = stop;
    }

    [Simulate]
    void Rolls(PurrNavMeshAgent agent)
    {
        transform.position = Vector3.MoveTowards(transform.position, agent.steeringTarget, 2 * Match.deltaTime); // expect: PCS0900
        agent.nextPosition = transform.position;
        if (!jumps)
            return;
        jumps = false;
        if (!agent.Warp(stop))
            agent.ResetPath();
    }
}
