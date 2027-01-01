using Godot;

public partial class Raft : Buoy
{
    public override void _IntegrateForces(PhysicsDirectBodyState3D state) => base._IntegrateForces(state);

    public override void _Process(double delta) => _IntegrateForces(null);
}
