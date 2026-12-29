using Godot;
using PurrNet;
using PurrNet.Cheetah;

public struct Main : IScene { }

public partial class Player : SimulatedCharacterBody2D
{
    public int Coins;

    [Simulate]
    void Look()
    {
        if (Match.TryGetLocalPlayer<Player>(out var me)) Coins++; // expect: PCS0587
    }

    [Command]
    public void Buy([Sender] Node3D buyer = null) => Coins++; // expect: PCS0027
}
