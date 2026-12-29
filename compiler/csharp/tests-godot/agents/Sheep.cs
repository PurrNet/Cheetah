using Godot;
using PurrNet.Cheetah;

public partial class Sheep : SimulatedIdentity
{
    [Export] public Vector3 Pasture;
    public int Meals;

    // The agent handed to the method
    [Simulate]
    void Graze(PurrNavigationAgent3D agent)
    {
        agent.TargetPosition = Pasture;
        Position += (agent.GetNextPathPosition() - Position).LimitLength(Match.DeltaTime);
    }

    [On<Events.TargetReached>]
    void Full() => Meals++;
}
