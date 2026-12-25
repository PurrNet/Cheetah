using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Physics2DTest", tickRate = 60)]

public struct Main : IScene { }

public partial class Walker2D : SimulatedCharacterBody2D
{
    public float Speed = 4f;
    public bool OnGround;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Walker2D());
        Spawn(new Crate2D());
    }

    [Simulate]
    void Step()
    {
        Velocity = new Vector2(Speed, 0f).Rotated(0.1f);
        MoveAndSlide();
        OnGround = IsOnFloor();
    }
}
