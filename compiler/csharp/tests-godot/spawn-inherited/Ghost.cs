using Godot;
using PurrNet.Cheetah;

namespace Game;

public partial class Ghost : Enemy
{
    [Export] public int Fades = 2;

    public override int Strength() => Fades;
}
