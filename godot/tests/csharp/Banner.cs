using Godot;
using PurrNet.Cheetah;

// Copied into DemoCSharp by the live C# tests alone: predicted by who has their camera on its side (net_csharp.gd)
public partial class Banner : SimulatedIdentity
{
    [Export] public float Side = 1f;
    public int Age;

    [Simulate]
    void Grow() => Age += 1;

    public int GetAge() => Age;
}

public static partial class Sides
{
    [ShouldPredict]
    static bool IsOnTheirSide(Banner banner, PlayerID player) => PlayerCamera.Of(player).Position.X * banner.Side > 0f;
}
