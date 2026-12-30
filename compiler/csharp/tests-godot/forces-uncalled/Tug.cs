using Godot;

// ...nor does its base's, which nothing but this calls
public partial class Tug : Rocket
{
    public override void _IntegrateForces(PhysicsDirectBodyState3D state) => base._IntegrateForces(state); // expect: PCS0947
}
