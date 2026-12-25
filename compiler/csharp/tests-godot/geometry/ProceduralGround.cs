using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "GodotGeometryTest", tickRate = 60)]

public struct Main : IScene { }

public partial class ProceduralGround : SimulatedIdentity
{
    public int Triangles;
    public Vector3 BoundsCenter;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new ProceduralGround(), new PurrMeshCollider());
    }

    [On<Events.Spawned>]
    void Build(PurrMeshCollider mc)
    {
        var mesh = new Geometry.Mesh();
        var heights = new List<float>();
        for (int z = 0; z < 5; z++)
            for (int x = 0; x < 5; x++)
                heights.Add(0.25f * (x + z));
        mesh.AddGrid(Vector3.Zero, new Vector2(8f, 8f), new Vector2I(4, 4), heights);
        mesh.Weld(0f);
        mesh.RecalculateNormals();
        if (mesh.Valid())
        {
            Triangles = mesh.TriangleCount();
            BoundsCenter = mesh.GetBounds().Center();
            mc.Set(mesh);
        }
    }
}
