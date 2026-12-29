using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Listed", tickRate = 60)]

public struct Main : IScene { }

// `[]` as an exported list's default, the way Godot's C# is written: plain nodes put in the scene for their place,
// read where the ship is moved
public partial class Ship : SimulatedIdentity
{
    [Export] public Node3D[] ContactPoints = [];
    [Export] public Marker3D[] Guns = [];
    [Export] public float[] Heights = [0.5f, 1f];
    public List<Vector3> Path = [];
    public float Clear = 1f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Ship());
        Spawn(new Diver());
    }

    [Simulate]
    void Move()
    {
        var sum = Vector3.Zero;
        foreach (var contactPoint in ContactPoints)
            sum += contactPoint.GlobalPosition; // expect: PCS0938
        if (ContactPoints.Length > 0)
            GlobalPosition = sum / ContactPoints.Length + Vector3.Up * Heights[0];
        Path = [GlobalPosition, .. Path]; // expect: PCS0916
        if (Path.Count > 4) Path = [];
    }

    // ...and as what a query passes by
    [Simulate]
    void Look()
    {
        var space = GetWorld3D().DirectSpaceState;
        foreach (var gun in Guns)
        {
            if (gun == null) continue;
            var ray = PhysicsRayQueryParameters3D.Create(gun.GlobalPosition, gun.GlobalPosition + Vector3.Down * 4f);
            ray.Exclude = [];
            var hits = space.IntersectRay(ray);
            if (hits.Count > 0) Clear = 0f;
        }
    }
}
