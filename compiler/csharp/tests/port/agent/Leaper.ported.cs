using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// One that brings itself over its links, as Unity's own example does, and a class beside it that is handed what it says of one.
[RequireComponent(typeof(PurrNavMeshAgent))]
public class Leaper : SimulatedIdentity
{
    public LinkNotes notes;
    PurrNavMeshAgent agent;
    float t;
    Vector3 from;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        agent = GetComponent<PurrNavMeshAgent>();
        agent.autoTraverseOffMeshLink = false;
    }

    [Simulate]
    void OnTick()
    {
        if (!agent.isOnOffMeshLink) { t = 0; from = transform.position; return; }
        Navigation.OffMeshLinkData data = agent.currentOffMeshLinkData;
        notes.Took(data);
        t = Mathf.Min(1, t + Match.deltaTime / 0.5f);
        transform.position = Vector3.Lerp(from, data.endPos + Vector3.up * agent.baseOffset, t) + Vector3.up * (8f * (t - t * t));
        if (t >= 1) agent.CompleteOffMeshLink();
    }
}
