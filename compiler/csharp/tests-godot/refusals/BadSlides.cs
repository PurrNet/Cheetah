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
        var tested = MoveAndCollide(Velocity, true); // expect: PGC0003
        var last = GetLastSlideCollision();
        if (last == null) return;
        tested = MoveAndCollide(Velocity, safeMargin: 0.1f); // expect: PGC0003
        Velocity = last.GetColliderVelocity(); // expect: PGC0003
        Scale = Vector3.One * 2; // expect: PGC0003
    }
}
