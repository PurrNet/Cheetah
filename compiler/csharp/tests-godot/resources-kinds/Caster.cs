using Godot;
using PurrNet.Cheetah;

namespace Game;

public partial class Caster : SimulatedIdentity
{
    [Export] public Effect Cast;
    [Export] public Target At;
    public int Paid;

    [Simulate]
    void Step()
    {
        if (Cast != null && At != null) Cast.Land(At, 2);
        if (Cast != null) Paid += Cast.Cost + Cast.Uses;
        Cast.Count(ref Paid);
        Paid += Worth(Cast);
        if (Cast is Burn or Push) Paid++;
        if (Cast is Burn burn && burn.Heat > 1f) Paid += Worth(burn);
        Paid += Cast switch { Burn { Heat: > 3f } => 3, Push => 2, _ => 0 };
    }

    int Worth(Effect of) => 1;
    int Worth(Burn of) => 2;
}
