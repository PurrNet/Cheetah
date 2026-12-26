using Godot;
using PurrNet.Cheetah;

// A platform has no size of its own in the match: it goes by that of a node it's under
public partial class BadPlate : SimulatedAnimatableBody3D
{
    [Simulate]
    void Grow() => Scale *= 1.01f; // expect: PGC0003
}
