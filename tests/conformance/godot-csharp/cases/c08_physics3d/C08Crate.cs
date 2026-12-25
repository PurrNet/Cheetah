using Godot;
using PurrNet.Cheetah;

[assembly: Settings(title = "C08Physics3D", tickRate = 60)]

public struct Main : IScene { }

public partial class C08Crate : SimulatedRigidBody3D
{
    public int Ticks;
    public int SolidTouched;
    public bool RayHitFloor;
    public float RayHitY;

    [Simulate]
    void Step()
    {
        Ticks += 1;
        var space = GetWorld3D().DirectSpaceState;
        var query = PhysicsRayQueryParameters3D.Create(Position + Vector3.Up * 3f, Position + Vector3.Down * 4f);
        var hit = space.IntersectRay(query);
        if (hit.Count > 0)
        {
            RayHitFloor = true;
            var p = hit["position"].AsVector3();
            RayHitY = p.Y;
        }
    }

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        SolidTouched += 1;
    }
}
