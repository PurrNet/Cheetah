using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// One that only stands, on what compiler/tests/e2e/godot_character3d.purr puts under it, and jumps when told
public partial class Rider3D : SimulatedCharacterBody3D
{
    public bool Jump;
    public bool OnGround;
    public Vector3 Carried;

    [Simulate]
    void Step()
    {
        var vel = Velocity;
        vel.Y -= 9.8f * Match.DeltaTime;
        if (IsOnFloor())
        {
            vel = Vector3.Zero;
            if (Jump) vel.Y = 5f;
            Jump = false;
        }
        Velocity = vel;
        MoveAndSlide();
        OnGround = IsOnFloor();
        Carried = GetPlatformVelocity();
    }
}
