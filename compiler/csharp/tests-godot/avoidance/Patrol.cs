using Godot;
using PurrNet.Cheetah;

// Every setting, and a node that goes by itself where avoidance is off
public partial class Patrol : SimulatedCharacterBody3D
{
    PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [On<Events.Spawned>]
    void Begin()
    {
        agent.AvoidanceEnabled = true;
        agent.Radius = 0.6f;
        agent.Height *= 1.8f;
        agent.MaxSpeed = 6f;
        agent.NeighborDistance = 12f;
        agent.MaxNeighbors = 4;
        agent.MaxNeighbors++;
        agent.TimeHorizonAgents = 1.5f;
        agent.AvoidanceLayers = 1 | 1 << 2;
        agent.AvoidanceMask |= 4;
        agent.AvoidanceMask &= ~2u;
        agent.AvoidancePriority = 0.5f;
        agent.Use3DAvoidance = false;
        agent.KeepYVelocity = !agent.KeepYVelocity;
        agent.SetAvoidanceLayerValue(2, true);
        agent.SetAvoidanceMaskValue(3, agent.GetAvoidanceMaskValue(2) || agent.GetAvoidanceLayerValue(1));
        if ((agent.AvoidanceLayers & 4) != 0) agent.AvoidanceLayers = agent.AvoidanceMask;
    }

    [Simulate]
    void Walk()
    {
        var wanted = Position.DirectionTo(agent.GetNextPathPosition()) * 4f;
        if (agent.AvoidanceEnabled) agent.Velocity = wanted;
        else Go(wanted);
    }

    [On<Events.VelocityComputed>]
    void Safe(Events.VelocityComputed e) => Go(e.SafeVelocity);

    void Go(Vector3 velocity)
    {
        Velocity = velocity;
        MoveAndSlide();
    }

    [Simulate]
    void Slow()
    {
        agent.Velocity *= 0.5f;
        if (agent.Velocity.Length() < 0.1f) agent.AvoidanceEnabled = false;
    }
}
