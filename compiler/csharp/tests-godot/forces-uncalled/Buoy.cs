using Godot;
using PurrNet.Cheetah;

// What the game's own code calls runs there: this one by the Raft's
public partial class Buoy : SimulatedRigidBody3D
{
    public override void _IntegrateForces(PhysicsDirectBodyState3D state) { }
}
