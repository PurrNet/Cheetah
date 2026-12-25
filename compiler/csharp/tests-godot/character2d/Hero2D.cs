using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Character2DTest", tickRate = 60)]

public struct Main : IScene { }

// A platformer's hero, run by compiler/tests/e2e/godot_character2d.purr, which places it, its floor, wall and ledge
public partial class Hero2D : SimulatedCharacterBody2D
{
    public float Speed;
    public float JumpSpeed;
    public int Jumps;
    public bool OnGround;
    public bool AtWall;
    public Vector2 Carried;

    // One with no shape of its own, which moves as a point
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Hero2D());
        Spawn(new Slides2D());
        Spawn(new Drifts2D());
    }

    [Simulate]
    void Step()
    {
        var vel = Velocity;
        vel.X = Speed;
        vel.Y += 980f * Match.DeltaTime;
        if (JumpSpeed > 0f && Jumps == 0 && IsOnFloor())
        {
            vel.Y = -JumpSpeed;
            Jumps += 1;
        }
        Velocity = vel;
        MoveAndSlide();
        OnGround = IsOnFloor();
        AtWall = IsOnWall();
        Carried = GetPlatformVelocity();
    }
}
