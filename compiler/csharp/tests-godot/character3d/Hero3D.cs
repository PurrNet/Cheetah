using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Character3DTest", tickRate = 60)]

public struct Main : IScene { }

public partial class Hero3D : SimulatedCharacterBody3D
{
    public float Speed = 5f;
    public float JumpSpeed = 6f;
    public int Jumped;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Hero3D());
        Spawn(new Rider3D());
        Spawn(new Slides3D());
        Spawn(new Drifts3D());
    }

    [Simulate]
    void Step()
    {
        var vel = Velocity;
        vel.X = Speed;
        if (IsOnFloor())
        {
            vel.Y = JumpSpeed;
            Jumped += 1;
        }
        else
        {
            vel.Y -= 9.8f * Match.DeltaTime;
        }
        Velocity = vel;
        MoveAndSlide();
        if (IsOnWall())
        {
            var wn = GetWallNormal();
            if (wn.X != 0f)
                Velocity = new Vector3(0f, Velocity.Y, Velocity.Z);
        }
    }
}
