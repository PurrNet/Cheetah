using Godot;
using PurrNet.Cheetah;

// A body that passes itself by, its own RID listed in `[...]`, set after and where the query is made
public partial class Diver : SimulatedRigidBody3D
{
    public bool Near;
    public float Fall;

    [Simulate]
    void Look()
    {
        var space = GetWorld3D().DirectSpaceState;
        var ray = PhysicsRayQueryParameters3D.Create(GlobalPosition, GlobalPosition + Vector3.Down * 4f);
        ray.Exclude = [GetRid()];
        var hits = space.IntersectRay(ray);
        Near = hits.Count > 0;
        var query = new PhysicsShapeQueryParameters3D
        {
            Shape = new SphereShape3D { Radius = 0.5f },
            Transform = GlobalTransform,
            Motion = Vector3.Down * 4f,
            Exclude = [GetRid()],
        };
        var cast = space.CastMotion(query);
        Fall = cast[0];
    }
}
