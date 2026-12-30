using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "GodotCSharpAvoidance", tickRate = 60)]

public struct Main : IScene { }

// Says how it wants to go, and moves as it's told
public partial class Walker : SimulatedCharacterBody3D
{
    [Export] public Marker Goal;
    [Export] public float Speed = 4f;
    public float Furthest;

    protected PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [Simulate]
    void Walk()
    {
        if (Goal != null) agent.TargetPosition = Goal.Position;
        agent.Velocity = Position.DirectionTo(agent.GetNextPathPosition()) * Speed;
    }

    [On<Events.VelocityComputed>]
    protected virtual void Safe(Events.VelocityComputed e)
    {
        Velocity = e.SafeVelocity;
        MoveAndSlide();
    }

    [Simulate, After(nameof(Safe))]
    void Measure() => Furthest = Mathf.Max(Furthest, Position.Length());

    [On<Events.VelocityComputed>, Local]
    void Show(Events.VelocityComputed e) => GD.Print(e.SafeVelocity);
}
