using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Reads the angles it was made with
public partial class Bolt : SimulatedIdentity
{
    public float Heading;

    [Simulate] void Fly() => Heading = Rotation.Y;
}
