using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "2D rigid bodies asked for", tickRate = 60)]

public struct Main : IScene { }

// ../is-rigid-body's in 2D, asked by a static rule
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
        if (t.Other is RigidBody2D) magnet.Loose += 1;
    }
}
