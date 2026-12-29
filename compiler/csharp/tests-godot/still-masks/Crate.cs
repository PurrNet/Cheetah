using Godot;
using PurrNet.Cheetah;

public partial class Crate : SimulatedRigidBody3D
{
    [Simulate] void Step() { CollisionMask = 4; }
}
