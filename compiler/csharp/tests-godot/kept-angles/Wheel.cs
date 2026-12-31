using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// Goes on past 90 degrees, by an angle of its own
public partial class Wheel : SimulatedIdentity
{
    [Simulate] void Roll() => Rotation += new Vector3(3f * DeltaTime, 0, 0);
}
