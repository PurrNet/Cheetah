using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public partial class Prober : SimulatedCharacterBody2D
{
    [Export] public RayCast2D Ground;
    public Vector2 Spot, Normal;
    public bool Off;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Prober());

    [Simulate]
    void Step()
    {
        Position += Vector2.Down;
        Ground.TargetPosition += new Vector2(0, 5);
        Ground.ForceRaycastUpdate();
        Spot = Ground.GetCollisionPoint();
        Normal = Ground.GetCollisionNormal();
        Stop();
        Off = !GetNode<RayCast2D>("Ahead").IsColliding();
    }

    void Stop() => GetNode<RayCast2D>("Ahead").Enabled = false;
}
