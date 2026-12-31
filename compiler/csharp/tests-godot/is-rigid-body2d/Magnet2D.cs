using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "2D rigid bodies asked for", tickRate = 60)]

public struct Main : IScene { }

// ../is-rigid-body's in 2D, asked by a static rule, and by `as` alone
public partial class Magnet2D : SimulatedArea2D
{
    public int Loose;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        Spawn(new Magnet2D());
        Spawn(new Crate2D());
        Spawn(new Hero2D());
    }
}

public static class Rules
{
    [On<Events.Touched2D>]
    static void Pull(Events.Touched2D t, Magnet2D magnet)
    {
        var body = t.Other as RigidBody2D;
        if (body != null) magnet.Loose += 1;
    }
}
