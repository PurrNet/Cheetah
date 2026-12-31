// One that brings itself over, as Unity's own example does.

using PurrNet.Cheetah;
using UnityEngine;

public class Leaper : SimulatedIdentity
{
    PurrNavMeshAgent agent;
    public Vector3 post;
    public bool goes;
    public float t;
    public Vector3 from;

    void Awake() => agent = GetComponent<PurrNavMeshAgent>();

    [Simulate]
    void Goes()
    {
        if (!goes)
            return;
        goes = false;
        agent.autoTraverseOffMeshLink = false;
        agent.SetDestination(post);
    }

    [Simulate]
    void Leap()
    {
        if (!agent.isOnOffMeshLink) { t = 0; from = transform.position; return; }
        t = Mathf.Min(1, t + Match.deltaTime / 0.5f);
        var to = agent.currentOffMeshLinkData.endPos + Vector3.up * agent.baseOffset;
        transform.position = Vector3.Lerp(from, to, t) + Vector3.up * (8f * (t - t * t)); // expect: PCS0900
        if (t >= 1) agent.CompleteOffMeshLink();
    }
}
