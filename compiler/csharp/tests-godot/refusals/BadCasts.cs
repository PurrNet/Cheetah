using Godot;
using PurrNet.Cheetah;

// A shape cast reads its fraction from a local, of a query with its shape set in the method
public partial class BadCasts : SimulatedRigidBody3D
{
    public float Clear;

    [Simulate]
    void Probe()
    {
        var space = GetWorld3D().DirectSpaceState;
        var bare = new PhysicsShapeQueryParameters3D { Transform = GlobalTransform, Motion = Vector3.Down };
        var none = space.CastMotion(bare); // expect: PCS0200
        var query = new PhysicsShapeQueryParameters3D { Shape = new SphereShape3D(), Transform = GlobalTransform, Motion = Vector3.Down };
        Clear = space.CastMotion(query)[0]; // expect: PCS0200
        var cast = space.CastMotion(query);
        Clear = cast[2]; // expect: PCS0200
    }
}
