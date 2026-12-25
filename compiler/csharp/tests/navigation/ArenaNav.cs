using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "NavigationTest", tickRate = 60)]

public struct Main : IScene { }

public class ArenaNav : SimulatedIdentity
{
    public bool built;
    public int triangles;
    public int cornersFound;
    public bool rayBlocked;
    public Vector3 snapped;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new ArenaNav());
    }

    [On<Events.Spawned>]
    void BuildAndQuery()
    {
        var mesh = new Geometry.Mesh();
        mesh.AddGrid(Vector3.zero, new Vector2(12f, 12f), new Vector2Int(4, 4));
        var nav = Navigation.NavMesh.FromMesh(mesh);
        built = nav.built;
        triangles = nav.TriangleCount();
        int tri = nav.Nearest(new Vector3(-4f, 0f, -4f), out Vector3 onSurface);
        if (tri >= 0)
            snapped = onSurface;
        rayBlocked = nav.Raycast(new Vector3(-4f, 0f, -4f), new Vector3(4f, 0f, 4f), out Vector3 hit);
        var path = new List<Vector3>();
        var status = nav.FindPath(new Vector3(-4f, 0f, -4f), new Vector3(4f, 0f, 4f), path);
        if (status == Navigation.PathStatus.Complete)
            cornersFound = path.Count;
    }
}
