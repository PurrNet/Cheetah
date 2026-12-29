// One that makes others with an agent. It keeps one's as it makes it, and sends it from the next tick on, once the object is
// there; another is made with its settings and where it's to go, as the lines after the Instantiate say.

using PurrNet.Cheetah;
using UnityEngine;

public class Den : SimulatedIdentity
{
    public GameObject wolfPrefab;
    public Vector3 prey;
    public bool opens, sends;

    public PurrNavMeshAgent wolf, sent;
    public bool hunts;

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
        sent.SetDestination(prey);
        // ...and with no name for it, at rest until it's told to go on
        var resting = Instantiate(wolfPrefab, transform.position, Quaternion.identity).GetComponent<PurrNavMeshAgent>();
        resting.destination = prey;
        resting.isStopped = true;
    }
}
