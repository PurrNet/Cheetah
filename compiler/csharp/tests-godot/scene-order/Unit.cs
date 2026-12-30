using Godot;
using PurrNet.Cheetah;

namespace Game;

public partial class Unit : SimulatedIdentity
{
    public int Hp = 1;
    public Unit Target;
    public PackedScene Gun;
    public PackedScene Known => GD.Load<PackedScene>("res://unit.tscn");

    public int Under() => GetChildCount();
}
