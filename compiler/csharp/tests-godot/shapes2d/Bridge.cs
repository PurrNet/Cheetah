using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// A concave polygon goes off whole, and a character's own shape
public partial class Bridge : SimulatedStaticBody2D
{
    [Export] public CollisionPolygon2D Hull;
    public int Ticks;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Bridge());
        Spawn(new Ghost());
    }

    [Simulate]
    void Step()
    {
        if (++Ticks == 30) Hull.Disabled = true;
        if (Ticks == 90) GetNode<CollisionPolygon2D>("Hull").Disabled = false;
    }
}
