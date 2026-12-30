using Godot;
using PurrNet.Cheetah;

namespace Game;

// What most of the scenes have at their roots: a plain node, with another under it
public partial class Unit : SimulatedIdentity
{
    [Export] public Unit Gun;
    [Export] public PackedScene Drops;
    public int Hp = 1;
    public Unit Target;

    public void Hurt(int by) => Hp -= by;
}
