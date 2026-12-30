using Godot;
using PurrNet.Cheetah;

public partial class Bird : SimulatedIdentity
{
    [Export] public Vector3 Goal;
    public float Flown;
    public int Told;

    // Nothing of its agent's is named but the event
    [On<Events.VelocityComputed>, Before(nameof(Crowd.Fly))]
    void Count() => Told++;
}
