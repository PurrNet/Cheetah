using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "KeptAngles", tickRate = 60)]

namespace Game;

public struct Main : IScene { }

public static class Tower
{
    [Simulate]
    static void Lean(Raft raft)
    {
        raft.Rotation -= new Vector3(0, 0, DeltaTime * 0.5f);
        raft.Quaternion = Quaternion.Identity;
    }
}

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e)
    {
        Spawn(new Wheel());
        Spawn(new Door());
        Spawn(new Gun());
        Spawn(new Turret());
        Spawn(new Hero());
        Spawn(new Raft());
        Spawn(new Looker());
        Spawn(new Bolt());
    }
}
