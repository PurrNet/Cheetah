using Godot;
using PurrNet.Cheetah;

// A plain node, whose Basis turns and scales a direction
public partial class Mark : SimulatedIdentity
{
    public Vector3 Facing, World, Ahead;

    [Simulate]
    void Step()
    {
        Facing = Transform.Basis * Vector3.Forward;
        World = GlobalTransform.Basis * Vector3.Forward;
        Ahead = -Transform.Basis.Z;
    }
}
