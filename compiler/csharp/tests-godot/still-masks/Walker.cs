using Godot;
using PurrNet.Cheetah;

public partial class Walker : SimulatedCharacterBody3D
{
    [Simulate] void Step() { CollisionMask = 4; MoveAndSlide(); }
}
