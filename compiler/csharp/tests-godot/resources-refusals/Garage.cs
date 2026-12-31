using Godot;
using PurrNet.Cheetah;

// A Resource class that extends a generic one, and an abstract one with none under it
public partial class Garage : SimulatedIdentity
{
    [Export] public Wheel Front;
    [Export] public Paint Coat;
    public int Size;
    public bool Painted;

    [Simulate] void Step() { Size = Front.Size; Painted = Coat != null; }
}
