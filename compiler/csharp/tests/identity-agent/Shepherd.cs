// One that sends other objects' agents: a field the Inspector fills, a list, another object's by GetComponent, and those a
// search finds.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Shepherd : SimulatedIdentity
{
    public PurrNavMeshAgent dog;
    public List<PurrNavMeshAgent> flock;
    public GameObject other;
    public Vector3 home, pasture;
    public bool sent, reaches, calls;
    public float was, slowest;
    public int agents;

    [Simulate]
    void Sends()
    {
        if (dog == null)
            return;
        if (!sent)
        {
            sent = dog.SetDestination(pasture);
            reaches = dog.pathStatus == Navigation.PathStatus.Complete && dog.hasPath;
        }
        else if (calls)
        {
            calls = false;
            dog.destination = home;
            dog.speed = 6;
            dog.avoidancePriority = flock.Count;
            dog.obstacleAvoidanceType = dog.avoidancePriority < 10 ? ObstacleAvoidanceType.HighQualityObstacleAvoidance : ObstacleAvoidanceType.NoObstacleAvoidance;
        }
        was = dog.Previous().remainingDistance;
    }

    // A player's to say
    [Command, WithOwnership]
    void Rank(int to, ObstacleAvoidanceType quality)
    {
        if (dog == null)
            return;
        dog.avoidancePriority = to;
        dog.obstacleAvoidanceType = quality;
    }

    [Simulate]
    void Gathers()
    {
        foreach (var sheep in flock)
            if (!sheep.hasPath) // expect: PCS0938
                sheep.SetDestination(home);
        if (other != null && other.TryGetComponent(out PurrNavMeshAgent stray) && stray.isOnNavMesh)
            stray.Move(Vector3.right * Match.deltaTime);
    }

    [Simulate]
    void Counts()
    {
        agents = FindObjectsByType<PurrNavMeshAgent>(FindObjectsSortMode.None).Length; // expect: PCS0933
        slowest = 1000;
        if (TryGetComponent(out PurrNavMeshAgent own)) // expect: PCS0901
            own.ResetPath();
        foreach (var agent in FindObjectsByType<PurrNavMeshAgent>(FindObjectsSortMode.None)) // expect: PCS0933
            slowest = Mathf.Min(slowest, agent.speed);
    }
}
