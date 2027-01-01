using Godot;
using PurrNet.Cheetah;

// Rays made in the call or in a local, with the settings the match's rays have: they pass over areas, don't start inside a
// shape unless told to, and look at every body
public partial class Looker : SimulatedRigidBody3D
{
    public bool Hit;
    public Vector3 At;

    PhysicsDirectSpaceState3D Space => GetWorld3D().DirectSpaceState;

    [Simulate]
    void InTheCall()
    {
        var hit = GetWorld3D().DirectSpaceState.IntersectRay(PhysicsRayQueryParameters3D.Create(Position, Position + Vector3.Forward * 5f));
        Hit = hit.Count > 0;
    }

    [Simulate]
    void Set()
    {
        var space = GetWorld3D().DirectSpaceState;
        var ray = PhysicsRayQueryParameters3D.Create(Position, Vector3.Zero);
        ray.Exclude = new Godot.Collections.Array<Rid> { GetRid() };
        ray.HitFromInside = true;
        ray.CollideWithBodies = true;
        ray.HitBackFaces = false;
        var hit = space.IntersectRay(ray);
        Hit = hit.Count > 0;
        if (Hit) At = hit["position"].AsVector3();
        var back = Simulated.Rewind3D();
        var then = back.IntersectRay(ray);
        Hit = then.Count > 0;
    }

    [Simulate]
    void ByProperty()
    {
        var ray = PhysicsRayQueryParameters3D.Create(Position, Vector3.One);
        var hit = Space.IntersectRay(ray);
        Hit = hit.Count > 0;
        var world = GetWorld3D();
        var again = world.DirectSpaceState.IntersectRay(ray);
        Hit = again.Count > 0;
    }
}
