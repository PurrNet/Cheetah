using Godot;
using PurrNet.Cheetah;

namespace Game;

public partial class Enemy : SimulatedIdentity
{
    [Export] public int Health = 3;

    [Simulate]
    void Grow() => Health += Strength();

    public virtual int Strength() => 1;
}
