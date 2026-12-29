using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Mover : SimulatedIdentity
{
    public float Speed = 1f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e) => Spawn(new Mover { Speed = 4f });

    [Simulate]
    void Move() => Position += Vector3.Right * Speed * Match.DeltaTime;
}
