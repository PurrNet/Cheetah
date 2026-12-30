using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

// Godot's methods called with their arguments named, in another order than the methods have them. C# works arguments
// out in the order they are written, so where that shows (`Next` counts its calls) they are worked out first.
public partial class Shooter : SimulatedRigidBody3D
{
    [Export] public PackedScene Shot;
    public int Calls;
    public float Reach;
    public Vector3 At;
    public bool Seen;

    float Next() => ++Calls;

    [Simulate]
    void Moves()
    {
        At = new Vector3(z: Next(), x: Next(), y: 0);
        Reach = Mathf.Lerp(weight: Next() / 100, from: Reach, to: Next());
        At += At.Lerp(weight: Next() / 100, to: GlobalPosition * Next()) * Mathf.Clamp(max: Next(), min: Next(), value: Next());
    }

    [Simulate]
    void Pushes()
    {
        ApplyForce(position: Vector3.Up * Next(), force: Vector3.Forward * Next());
        ApplyImpulse(position: Vector3.Up, impulse: Vector3.Forward * Next());
        while (Reach > Mathf.Min(b: Next(), a: Next()) && Calls < 500) Reach -= 1;
    }

    [Simulate]
    void Looks()
    {
        var space = GetWorld3D().DirectSpaceState;
        var hit = space.IntersectRay(PhysicsRayQueryParameters3D.Create(to: GlobalPosition + Vector3.Down * Next(), from: GlobalPosition + Vector3.Up * Next()));
        Seen = hit.Count > 0 && Reach < Mathf.Max(b: Next(), a: Next());
    }
}
