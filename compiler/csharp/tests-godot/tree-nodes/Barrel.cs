using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

namespace Game;

// A component's `Owner` is the node it's part of where that is the root of a scene, or that node's
public partial class Barrel : SimulatedComponent
{
    [Export] public PackedScene Flare;

    [Simulate]
    void Shoot() => Owner.AddChild(Flare.Instantiate<Turret>());
}
