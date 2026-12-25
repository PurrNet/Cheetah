using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "C01Lifecycle", tickRate = 60)]

public struct Main : IScene { }

public partial class C01Runner : SimulatedIdentity
{
    public int OrderLog;
    public int Ticks;
    public float Speed = 6.0f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new C01Runner(), new PurrNet.Cheetah.Builtins.Transform { localPosition = new Vector3(1.0f, 0.5f, 0.0f) });
    }

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        OrderLog = OrderLog * 10 + 1;
    }

    [On<Events.Spawned>]
    void OnSpawned()
    {
        OrderLog = OrderLog * 10 + 2;
    }

    [Simulate]
    void Tick()
    {
        Ticks += 1;
        Position = Position + new Vector3(Speed * Match.DeltaTime, 0.0f, 0.0f);
        if (Ticks >= 40)
            QueueFree();
    }
}
