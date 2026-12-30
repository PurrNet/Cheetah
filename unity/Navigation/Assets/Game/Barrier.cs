using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

// What shuts its doorway is an obstacle its code makes. And it drops crates, which are in the way from the moment they're there
public class Barrier : SimulatedIdentity
{
    public GameObject cratePrefab;

    [On<Events.Spawned>]
    void Shut() => Navigation.SetObstacle(this, new Navigation.Obstacle { size = new Vector3(0.4f, 2, 3.2f), carving = true });

    [Command]
    public void Lift([Sender] PlayerID sender = default) => Navigation.RemoveObstacle(this);

    [Command]
    public void Drop(Vector3 at, [Sender] PlayerID sender = default)
    {
        var crate = Instantiate(cratePrefab, at, transform.rotation).GetComponent<NavMeshObstacle>();
        crate.size = new Vector3(1, 1, 1.5f);
        crate.carving = true;
    }
}
