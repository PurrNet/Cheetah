// One that chases by its own object's PurrNavMeshAgent, as Unity's tutorials write it: kept in a field from its Awake, sent
// somewhere each tick, and asked how far it still has to go. And every member of an agent, read and set.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Chaser : SimulatedIdentity
{
    PurrNavMeshAgent agent;
    public Transform target;
    public int bites;
    public bool tunes;

    public float far, fast;
    public Vector3 next, end, stands, goes, wish;
    public bool way, here, waits;
    public int turns;
    public Navigation.PathStatus how;
    [Local] public float shown, left;
    [Local] public int drawn;

    void Awake() => agent = GetComponent<PurrNavMeshAgent>();

    [Simulate]
    void Chase()
    {
        if (target == null)
            return;
        agent.SetDestination(target.position);
        if (agent.remainingDistance < 1.5f)
            bites++;
    }

    // What it can be asked
    [Simulate]
    void Ask(PurrNavMeshAgent agent)
    {
        far = agent.remainingDistance;
        fast = agent.velocity.magnitude;
        wish = agent.desiredVelocity;
        next = agent.steeringTarget;
        end = agent.pathEndPosition;
        stands = agent.nextPosition;
        goes = agent.destination;
        way = agent.hasPath && !agent.pathPending;
        here = agent.isOnNavMesh;
        how = agent.pathStatus;
        turns = agent.corners.Length;
        foreach (var corner in agent.corners)
            end = corner;
        waits = agent.isStopped || !agent.enabled || agent.remainingDistance == Mathf.Infinity;
    }

    // ...and told
    [Simulate]
    void Tune()
    {
        if (!tunes)
            return;
        tunes = false;
        var agent = GetComponent<PurrNavMeshAgent>();
        agent.speed *= 2;
        agent.angularSpeed = 360;
        agent.acceleration += 4;
        agent.stoppingDistance = agent.radius * 2;
        agent.autoBraking = !agent.autoBraking;
        agent.baseOffset = 0;
        agent.radius = 0.25f;
        agent.height = 1.8f;
        agent.updateRotation = agent.updatePosition;
        agent.areaMask |= 1 << 3;
        agent.areaMask &= ~(1 << 4);
        agent.agentType = "";
        goes = agent.destination = agent.nextPosition;
        agent.isStopped = false;
        agent.velocity = Vector3.zero;
        agent.enabled = true;
    }

    [View]
    void Shows(PurrNavMeshAgent agent)
    {
        shown = agent.velocity.magnitude;
        left = agent.remainingDistance;
        drawn = agent.corners.Length;
    }
}
