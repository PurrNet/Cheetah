using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// A door whose NavMeshObstacle carves: the match reads and sets the same component, so its lines stay as they are.
public class Door : SimulatedIdentity
{
    public float opensAt = 5;
    [SerializeField] NavMeshObstacle blocks;
    bool open;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        blocks.carving = true;
        blocks.carveOnlyStationary = false;
        blocks.size = new Vector3(2, 2, 0.2f);
    }

    [Simulate]
    void OnTick()
    {
        if (open || Match.time < opensAt)
            return;
        open = true;
        blocks.enabled = !open;
    }
}
