using Godot;

// ...and this one by its base's `_Process`
public partial class Barge : Raft
{
    public override void _IntegrateForces(PhysicsDirectBodyState3D state) { }
}
