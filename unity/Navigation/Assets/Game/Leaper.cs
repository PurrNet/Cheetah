using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// Someone who goes over links their own way: their Auto Traverse Off Mesh Link is off, so each is theirs to cross, in a leap
public class Leaper : SimulatedIdentity
{
    public Vector3 goal;
    public int leaps;
    [System.NonSerialized] public Navigation.OffMeshLinkData last;
    public List<Vector3> trail = new List<Vector3>();

    PurrNavMeshAgent agent;
    Vector3 from;
    float t;

    [On<Events.EarlySpawned>]
    void Setup() => agent = GetComponent<PurrNavMeshAgent>();

    [Command]
    public void Go([Sender] PlayerID sender = default) => agent.SetDestination(goal);

    [Simulate]
    void Walk()
    {
        Leap();
        trail.Add(transform.position);
    }

    void Leap()
    {
        if (!agent.isOnOffMeshLink) { t = 0; from = transform.position; return; }
        t = Mathf.Min(1, t + Match.deltaTime / 0.5f);
        var to = agent.currentOffMeshLinkData.endPos + Vector3.up * agent.baseOffset;
        transform.position = Vector3.Lerp(from, to, t) + Vector3.up * (8f * (t - t * t));
        if (t < 1) return;
        last = agent.currentOffMeshLinkData;
        agent.CompleteOffMeshLink();
        leaps++;
    }
}
