using Godot;
using PurrNet.Cheetah;

public partial class Hero : SimulatedCharacterBody3D
{
    [Export] public PlayerID Who;
    [Export] public int Team;
}
