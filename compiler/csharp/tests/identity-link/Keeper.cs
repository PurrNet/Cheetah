// One that turns others' links: through a field of the Inspector's, a lookup, a search, and of what it just made.

using PurrNet.Cheetah;
using Unity.AI.Navigation;
using UnityEngine;
using UnityEngine.AI;

public class Keeper : SimulatedIdentity
{
    public NavMeshLink bridge;
    public OffMeshLink old;
    public Ladder ladder;
    public GameObject ladderPrefab;
    public bool shuts, drops, crosses, wanders;
    public int open;
    public Vector3 where;
    public NavMeshLink last;

    [Simulate]
    void Shuts()
    {
        if (!shuts || bridge == null)
            return;
        shuts = false;
        bridge.activated = false;
        bridge.width = 4;
        bridge.startTransform = transform;
        bridge.UpdateLink();
        if (ladder.TryGetComponent(out NavMeshLink its) && its.enabled && !its.occupied)
            its.activated = false;
        open = 0;
        foreach (var each in FindObjectsByType<NavMeshLink>(FindObjectsSortMode.None)) // expect: PCS0933
            if (each.activated)
                open++;
    }

    // Unity's older component, by its own names
    [Simulate]
    void Crosses()
    {
        if (!crosses || old == null || old.occupied)
            return;
        crosses = false;
        old.activated = !old.activated;
        old.biDirectional = false;
        old.costOverride = 2;
        old.autoUpdatePositions = true;
        old.startTransform = ladder.transform;
        old.area = NavMesh.GetAreaFromName("Jump");
        old.UpdatePositions();
    }

    // The object a link is on, which may have others
    [Simulate]
    void Wanders()
    {
        if (!wanders || bridge == null)
            return;
        where = bridge.transform.position;
        bridge.transform.position += Vector3.up; // expect: PCS0903
        if (bridge.gameObject != gameObject && bridge.CompareTag("Bridge"))
            open++;
        if (bridge.TryGetComponent(out Ladder steps))
            steps.open = true;
    }

    [Simulate]
    void Drops()
    {
        if (!drops)
            return;
        drops = false;
        var made = Instantiate(ladderPrefab, transform.position, Quaternion.identity).GetComponent<NavMeshLink>();
        made.endPoint = Vector3.forward * 6;
        made.activated = open > 0;
        made.width = 1;
        last = made;
    }
}
