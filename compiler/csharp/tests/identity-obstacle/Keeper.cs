// One that turns others' obstacles: through a field of the Inspector's, a lookup, a search, and of what it just made. And one
// that dies: its agent gives way to an obstacle where it lies.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Keeper : SimulatedIdentity
{
    public NavMeshObstacle gate;
    public Door door;
    public GameObject cratePrefab;
    public bool shuts, drops, dies;
    public int shut;
    public NavMeshObstacle last;

    [Simulate]
    void Shuts()
    {
        if (!shuts || gate == null)
            return;
        shuts = false;
        gate.enabled = true;
        gate.carving = true;
        gate.size = new Vector3(4, 2, 1);
        if (door != null)
            door.GetComponent<NavMeshObstacle>().enabled = false; // expect: PCS0938
        if (door.TryGetComponent(out NavMeshObstacle its) && its.enabled)
            its.radius = 2;
        shut = 0;
        foreach (var each in FindObjectsByType<NavMeshObstacle>(FindObjectsSortMode.None)) // expect: PCS0933
            if (each.enabled && each.carving)
                shut++;
    }

    [Simulate]
    void Drops()
    {
        if (!drops)
            return;
        drops = false;
        var crate = Instantiate(cratePrefab, transform.position, Quaternion.identity).GetComponent<NavMeshObstacle>();
        crate.carving = true;
        crate.carveOnlyStationary = false;
        crate.enabled = true;
        crate.size = new Vector3(3, 3, 3);
        last = crate;
    }

    [Simulate]
    void Dies(PurrNavMeshAgent agent, NavMeshObstacle body)
    {
        if (!dies)
            return;
        dies = false;
        agent.enabled = false;
        body.enabled = true;
    }
}
