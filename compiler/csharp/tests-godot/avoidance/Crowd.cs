using Godot;
using PurrNet.Cheetah;

public static class Crowd
{
    [Simulate]
    static void Wander(Bird bird, PurrNavigationAgent3D agent) => agent.Velocity = bird.Goal - bird.Position;

    [On<Events.VelocityComputed>]
    public static void Fly(Events.VelocityComputed e, Bird bird) => bird.Position += e.SafeVelocity * Match.DeltaTime;

    [On<Events.VelocityComputed>]
    static void Tire(Events.VelocityComputed safe, Bird bird, PurrNavigationAgent3D agent) => bird.Flown += safe.SafeVelocity.Length() / agent.MaxSpeed;
}
