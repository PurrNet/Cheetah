using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "GodotCSharpAgents", tickRate = 60)]

public struct Main : IScene { }

// Godot's NavigationAgent3D code, with the match's agent: every member simulated code can use of its own node's
public partial class Enemy : SimulatedCharacterBody3D
{
    [Export] public Enemy Target;
    [Export] public float Speed = 4f;
    public int Arrivals;
    public Vector3 Corner;
    public float Left;
    public List<Vector3> Way = new List<Vector3>();

    PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [Simulate]
    void Chase()
    {
        if (Target != null) agent.TargetPosition = Target.Position;
        if (agent.IsNavigationFinished()) return;
        Velocity = Position.DirectionTo(agent.GetNextPathPosition()) * Speed;
        MoveAndSlide();
    }

    [On<Events.Spawned>]
    void Start()
    {
        agent.PathDesiredDistance = 0.5f;
        agent.TargetDesiredDistance *= 2f;
        agent.PathMaxDistance = 3f;
        agent.PathHeightOffset -= 0.25f;
        agent.NavigationLayers = 3;
        agent.NavigationLayers |= 1 << 4;
        agent.NavigationLayers &= ~2u;
        if ((agent.NavigationLayers & 16) != 0) agent.NavigationLayers = CollisionLayer | 4u;
        else agent.NavigationLayers = (uint)Arrivals;
        agent.SetNavigationLayerValue(2, false);
    }

    [Simulate]
    void Look()
    {
        Left = agent.DistanceToTarget();
        if (agent.IsTargetReachable() && !agent.IsTargetReached()) Corner = agent.GetFinalPosition();
        Way.Clear();
        foreach (var corner in agent.GetCurrentNavigationPath()) Way.Add(corner);
        if (agent.GetCurrentNavigationPathIndex() < Way.Count && agent.GetNavigationLayerValue(2)) Corner = Way[agent.GetCurrentNavigationPathIndex()];
        Arrivals += (int)(agent.NavigationLayers & 1);
        if (agent.TargetPosition.Y > 2f) agent.TargetPosition += Vector3.Down;
    }

    [On<Events.NavigationFinished>]
    void Arrived() => Arrivals++;

    [On<Events.WaypointReached>]
    void Passed(Events.WaypointReached at) => Corner = at.Position;

    [On<Events.TargetReached>, Local]
    void Cheer() => GD.Print("there");

    protected void Flee(Vector3 from) => agent.TargetPosition = Position + (Position - from);
}
