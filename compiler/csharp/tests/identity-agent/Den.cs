// One that keeps the agent of the object it has just made, and sends it from the next tick on, once the object is there.

using PurrNet.Cheetah;
using UnityEngine;

public class Den : SimulatedIdentity
{
    public GameObject wolfPrefab;
    public Vector3 prey;
    public bool opens;

    public PurrNavMeshAgent wolf;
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
}
