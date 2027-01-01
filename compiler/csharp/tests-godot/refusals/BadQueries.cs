using Godot;
using PurrNet.Cheetah;

// What a query can't have in the match, and one whose shape or settings turn on how the method ran
public partial class BadQueries : SimulatedRigidBody3D
{
    public bool Hit;
    public int Count;

    [Simulate]
    void Shapes()
    {
        var space = GetWorld3D().DirectSpaceState;
        var query = new PhysicsShapeQueryParameters3D
        {
            Shape = new CylinderShape3D { Radius = 3f, Height = 4f }, // expect: PCS0200
            Transform = GlobalTransform,
            CollideWithBodies = false, // expect: PCS0200
            Margin = 2f, // expect: PCS0200
            Exclude = new Godot.Collections.Array<Rid> { GetRid(), GetRid(), default }, // expect: PCS0200
        };
        Count = space.IntersectShape(query).Count;
        var ball = new SphereShape3D { Radius = 1f, Margin = 2f }; // expect: PCS0200
        query.Transform *= Transform3D.Identity; // expect: PCS0200
        var at = GlobalTransform;
        at *= Transform3D.Identity; // expect: PCS0200
    }

    [Simulate]
    void Rays()
    {
        var space = GetWorld3D().DirectSpaceState;
        var ray = PhysicsRayQueryParameters3D.Create(Position, Vector3.Zero);
        ray.CollideWithBodies = false; // expect: PCS0200
        ray.HitBackFaces = Hit; // expect: PCS0200
        ray.HitFromInside = Hit; // expect: PCS0200
        ray.HitFromInside &= true; // expect: PCS0200
        var hit = space.IntersectRay(ray);
        Hit = hit.Count > 0;
        var picked = Hit ? ray : PhysicsRayQueryParameters3D.Create(Vector3.Up, Vector3.Zero); // expect: PCS0200
        var last = space.IntersectRay(picked);
        Hit = last.Count > 0;
    }

    [Simulate]
    void Branches()
    {
        var space = GetWorld3D().DirectSpaceState;
        var query = new PhysicsShapeQueryParameters3D { Shape = new SphereShape3D(), Transform = GlobalTransform };
        if (Hit) query.Shape = new BoxShape3D(); // expect: PCS0200
        Count = space.IntersectShape(query).Count;
        var other = new PhysicsShapeQueryParameters3D { Shape = new SphereShape3D(), Transform = GlobalTransform };
        for (int i = 0; i < 2; i++)
        {
            Count += space.IntersectShape(other).Count;
            other.Exclude = new Godot.Collections.Array<Rid> { GetRid() }; // expect: PCS0200
        }
    }
}
