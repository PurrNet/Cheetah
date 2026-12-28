using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "GodotCSharpTickOrder", tickRate = 60)]

public struct Main : IScene { }

public static class Spawner
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Pusher());
    }
}

// A method that pushes its body is before the physics step, as GDScript's tick is; ordered against another method it
// still is, and only an order that puts it after the step leaves it there: its own (Kick, after
// Look) or another method's naming it (Steady, which Watch, after the step, says it is before)
public partial class Pusher : SimulatedRigidBody3D
{
    public bool Ready;
    public float Seen;
    public int Turns;

    [Simulate]
    void Aim() => Ready = true;

    [Simulate]
    void Shove() => ApplyCentralImpulse(Vector3.Right);

    [Simulate, After(nameof(Aim))]
    void Push()
    {
        if (Ready) ApplyCentralImpulse(Vector3.Up);
    }

    [Simulate, After(Stages.Physics)]
    void Look() => Seen = LinearVelocity.Y;

    [Simulate, After(nameof(Look))]
    void Kick() => ApplyCentralImpulse(Vector3.Forward);

    [Simulate, After(Stages.Physics), Before(nameof(Steady))]
    void Watch() => Seen = LinearVelocity.X;

    [Simulate]
    void Steady() => ApplyCentralImpulse(Vector3.Down);

    // The animation's side is the game's own to say; with no animator in it, it's no order at all
    [Simulate, After(Stages.Animation)]
    void Aimed() => Turns++;
}
