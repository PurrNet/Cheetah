using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// RayCast3D nodes simulated code asks, by a field, a list and their paths, on a body
public partial class Prober : SimulatedCharacterBody3D
{
    [Export] public RayCast3D Ground;
    [Export] public RayCast3D[] Whiskers;
    [Export] public Gun Held;
    public Vector3 Spot, Normal;
    public bool Near, Floor;
    public int Met;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Prober());
        Spawn(new Gun());
    }

    [Simulate]
    void Step()
    {
        Position += Vector3.Up;
        Ground.ForceRaycastUpdate();
        if (Ground.IsColliding())
        {
            Spot = Ground.GetCollisionPoint();
            Normal = Ground.GetCollisionNormal();
            Floor = Ground.GetCollider() is Gun;
        }
        foreach (var whisker in Whiskers)
            if (whisker != null && whisker.IsColliding()) Met++;
        var ahead = GetNode<RayCast3D>("Ahead");
        ahead.TargetPosition = new Vector3(0, 0, -5);
        ahead.TargetPosition *= 2f;
        ahead.CollisionMask |= 4;
        if (!ahead.Enabled) ahead.Enabled = Near;
        else ahead.CollideWithAreas = true;
        ahead.Position += Vector3.Up;
        Near = Look() || Held.Sight.IsColliding();
    }

    bool Look()
    {
        GetNode<RayCast3D>("Ahead").ForceRaycastUpdate();
        return GetNode<RayCast3D>("Ahead").IsColliding() && (GetNode<RayCast3D>("Ahead").CollisionMask & 4) != 0;
    }
}
