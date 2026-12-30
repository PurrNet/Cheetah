using Godot;
using PurrNet.Cheetah;

// One that the game's own code calls runs there
public partial class Buoy : SimulatedRigidBody3D
{
    public override void _IntegrateForces(PhysicsDirectBodyState3D state) { }

    public override void _Process(double delta) => _IntegrateForces(null);
}
