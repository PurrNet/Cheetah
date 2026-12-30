// One who walks through the doors. With Auto Repath off it goes on by the way it had, and finds a new one when its code says.

using PurrNet.Cheetah;
using UnityEngine;

public class Guard : SimulatedIdentity
{
    public Vector3 post;
    public bool goes, stubborn, looks;
    public int lost;
    [Local] public bool old, finds;

    [Simulate]
    void Goes(PurrNavMeshAgent agent)
    {
        if (goes)
        {
            goes = false;
            agent.autoRepath = !stubborn;
            agent.SetDestination(post);
        }
        if (!agent.autoRepath && agent.isPathStale)
        {
            lost++;
            if (looks)
                agent.SetDestination(post);
        }
    }

    [View]
    void Shows(PurrNavMeshAgent agent)
    {
        old = agent.isPathStale;
        finds = agent.autoRepath;
    }
}
