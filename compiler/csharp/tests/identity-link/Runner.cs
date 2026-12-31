// Those who cross: one by themselves, and one with Auto Traverse Off Mesh Link unticked, who leaps.

using PurrNet.Cheetah;
using Unity.AI.Navigation;
using UnityEngine;
using UnityEngine.AI;

public class Runner : SimulatedIdentity
{
    public Vector3 post;
    public bool goes, shy, shuts;
    public int crossed, dropped;
    public Vector3 ahead;
    public NavMeshLink on;
    bool was;
    [Local] public bool over;
    [Local] public Vector3 lands;

    [Simulate]
    void Goes(PurrNavMeshAgent agent)
    {
        if (goes)
        {
            goes = false;
            agent.SetDestination(post);
        }
        if (agent.nextOffMeshLinkData.valid)
            ahead = agent.nextOffMeshLinkData.startPos;
        if (agent.isOnOffMeshLink && !was)
        {
            crossed++;
            OffMeshLink(agent.currentOffMeshLinkData);
            if (shuts)
                agent.ActivateCurrentOffMeshLink(false);
        }
        was = agent.isOnOffMeshLink;
    }

    void OffMeshLink(Navigation.OffMeshLinkData data)
    {
        if (data.linkType == OffMeshLinkType.LinkTypeDropDown)
            dropped++;
        on = data.owner;
        if (data.owner != null && data.owner.activated && data.activated)
            ahead = data.endPos;
        if ((NavMeshLink)data.owner is NavMeshLink its && its.width > 1)
            crossed += 10;
        var same = data.owner as NavMeshLink;
        if (same == null && shy)
            crossed += 100;
    }

    [View]
    void Shows(PurrNavMeshAgent agent)
    {
        over = agent.isOnOffMeshLink && agent.autoTraverseOffMeshLink;
        lands = agent.currentOffMeshLinkData.endPos;
    }
}
