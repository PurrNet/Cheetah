// Obstacles that code gives an object, and takes away again.

using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Crate : SimulatedIdentity
{
    public Vector3 size = Vector3.one;
    public bool lands, round, breaks, stands, shuts, falls;
    public Crate other;

    [On<Events.Spawned>]
    void Lands() => Navigation.SetObstacle(this, new Navigation.Obstacle { size = size, carving = true });

    [Simulate]
    void Changes()
    {
        if (round)
        {
            round = false;
            Navigation.SetObstacle(this, new Navigation.Obstacle { shape = NavMeshObstacleShape.Capsule, radius = 0.75f, height = size.y, carving = true, carveOnlyStationary = false });
        }
        if (lands)
        {
            lands = false;
            var under = new Navigation.Obstacle();
            under.enabled = !breaks;
            under.center = Vector3.up * 0.5f;
            under.radius = 2;
            under.shape = NavMeshObstacleShape.Capsule;
            if (under.height < size.y && under.shape == NavMeshObstacleShape.Capsule)
                under.height = size.y;
            Navigation.SetObstacle(other, under);
            Navigation.SetObstacle(other.entity, Plain());
        }
        if (!breaks)
            return;
        breaks = false;
        Navigation.RemoveObstacle(this);
        Navigation.RemoveObstacle(other.entity);
    }

    // ...and in Unity's words, one as Unity's comes
    [Simulate]
    void Stands()
    {
        if (!stands)
            return;
        stands = false;
        gameObject.AddComponent<NavMeshObstacle>();
    }

    // ...and set in the lines after, as Unity code does
    [Simulate]
    void Shuts()
    {
        if (!shuts)
            return;
        shuts = false;
        var made = gameObject.AddComponent<NavMeshObstacle>();
        made.carving = true;
        made.size = new Vector3(3f, 2f, 1f);
        made.center = Vector3.up;
    }

    [Simulate]
    void Falls()
    {
        if (!TryGetComponent(out NavMeshObstacle mine))
            return;
        if (falls)
            Destroy(mine);
        falls = false;
    }

    static Navigation.Obstacle Plain() => new Navigation.Obstacle();
}
