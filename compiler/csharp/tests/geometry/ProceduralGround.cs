using System.Collections.Generic;
using UnityEngine;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "GeometryTest", tickRate = 60)]

public struct Main : IScene { }

public class ProceduralGround : SimulatedIdentity
{
    public int Triangles;
    public ProceduralGround Next;
    public Vector3 BoundsCenter;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new ProceduralGround(), new PurrMeshCollider());
    }

    [Simulate] static void ResetMesh(ProceduralGround mine, PurrMeshCollider collider)
    {
        if (mine.Triangles < 0) collider.Clear();
    }

    [Simulate] void ClearNext()
    {
        if (Triangles < 0 && Next != null) Flatten(Next);
    }

    static void Flatten(ProceduralGround other) => other.GetComponent<PurrMeshCollider>().Clear(); // expect: PCS0938

    [On<Events.Spawned>]
    void Build()
    {
        var mesh = new Geometry.Mesh();
        var heights = new List<float>();
        for (int z = 0; z < 5; z++)
            for (int x = 0; x < 5; x++)
                heights.Add(0.25f * (x + z));
        mesh.AddGrid(Vector3.zero, new Vector2(8f, 8f), new Vector2Int(4, 4), heights);
        mesh.Weld(0f);
        mesh.RecalculateNormals();
        if (mesh.Valid())
        {
            Triangles = mesh.TriangleCount();
            BoundsCenter = mesh.GetBounds().Center();
            GetComponent<PurrMeshCollider>().Set(mesh);
        }
    }
}
