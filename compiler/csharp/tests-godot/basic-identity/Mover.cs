using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "BasicGodot", tickRate = 60, prediction = Prediction.Owned)]

public struct Main : IScene { }

public partial class Mover : SimulatedIdentity
{
    public float Speed = 5f;
    public int Steps;
    [Position] public Vector3 Tip;
    [Rotation] public Quaternion Turn;
    public static int TotalSteps;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Mover { Speed = 4f });
    }

    [Simulate]
    void Step()
    {
        Position += Vector3.Forward * Speed * Match.DeltaTime;
        Steps += 1;
        TotalSteps += 1;
        if (Steps > 100)
            QueueFree();
    }
}
