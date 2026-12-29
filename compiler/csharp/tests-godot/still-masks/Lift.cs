using Godot;
using PurrNet.Cheetah;

// A mask holds up only a body physics moves: a lift's and a walker's own go to what they read, not to the filter
public partial class Lift : SimulatedAnimatableBody3D
{
    [Simulate] void Step() { SetCollisionMaskValue(2, true); }
}
