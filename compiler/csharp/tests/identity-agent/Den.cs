// One that makes others with an agent. It keeps one's as it makes it, and sends it from the next tick on; another is made with
// its settings and where it's to go, as the lines after the Instantiate say; and more are asked things as they're made.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Den : SimulatedIdentity
{
    public GameObject wolfPrefab;
    public Vector3 prey;
    public bool opens, sends, asks;
    public int rank = 150;

    public PurrNavMeshAgent wolf, sent, asked, put;
    public bool hunts, way, lands;
    public float left, back;
    public Vector3 stands;

    [Simulate]
    void Hunt()
    {
        if (!opens)
            return;
        if (wolf != null)
            hunts = wolf.SetDestination(prey);
        else
        {
            var made = Instantiate(wolfPrefab, transform.position, Quaternion.identity);
            wolf = made.GetComponent<PurrNavMeshAgent>();
        }
    }

    [Simulate]
    void Send()
    {
        if (!sends)
            return;
        sends = false;
        var made = Instantiate(wolfPrefab, transform.position, Quaternion.identity);
        sent = made.GetComponent<PurrNavMeshAgent>();
        sent.speed = 8;
        sent.stoppingDistance = 1;
        sent.avoidancePriority = 10;
        sent.obstacleAvoidanceType = ObstacleAvoidanceType.GoodQualityObstacleAvoidance;
        sent.SetDestination(prey);
        // ...and with no name for it, at rest until it's told to go on
        var resting = Instantiate(wolfPrefab, transform.position, Quaternion.identity).GetComponent<PurrNavMeshAgent>();
        resting.destination = prey;
        resting.isStopped = true;
        resting.avoidancePriority = rank;
    }

    // What the ground says of one is there right after the line that sends it, before its object is
    [Simulate]
    void Ask()
    {
        if (!asks)
            return;
        asks = false;
        var made = Instantiate(wolfPrefab, transform.position, Quaternion.identity);
        asked = made.GetComponent<PurrNavMeshAgent>();
        asked.speed = Twice(4);
        asked.SetDestination(prey);
        way = asked.hasPath;
        left = asked.remainingDistance;
        put = Instantiate(wolfPrefab, transform.position, Quaternion.identity).GetComponent<PurrNavMeshAgent>();
        lands = put.Warp(prey);
        stands = put.nextPosition;
        if (put.SetDestination(transform.position))
            back = put.remainingDistance;
    }

    static float Twice(float by) => by * 2;
}
