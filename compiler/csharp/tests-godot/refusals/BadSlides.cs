using Godot;
using PurrNet.Cheetah;

public partial class BadSlides : SimulatedCharacterBody3D
{
    public override void _Process(double delta)
    {
        GD.Print(IsOnFloor()); // expect: PGC0010
        GD.Print(Velocity); // expect: PGC0010
    }

    [Simulate]
    void Step()
    {
        var last = GetLastSlideCollision();
        if (last == null) return;
        var tested = MoveAndCollide(Velocity, safeMargin: 0.1f); // expect: PGC0003
        if (TestMove(Transform3D.Identity, Velocity)) return; // expect: PGC0003
        if (TestMove(GlobalTransform, Velocity, last)) return; // expect: PGC0003
        Velocity = last.GetColliderVelocity(); // expect: PGC0003
        Scale = Vector3.One * 2; // expect: PGC0003
    }
}
