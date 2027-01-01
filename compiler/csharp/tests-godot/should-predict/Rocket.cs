using Godot;
using PurrNet.Cheetah;

public partial class Rocket : SimulatedIdentity
{
    public PlayerID Target;
    [Export] public float Speed = 3;
}
