using Godot;
using PurrNet;
using PurrNet.Cheetah;

// Its base is the kind of node it is, so a player's node is found with Match's calls
public partial class Player : SimulatedCharacterBody3D
{
    public int Coins = 100;
    public int Visits;

    public override void _PhysicsProcess(double delta) => MoveAndSlide();
}
