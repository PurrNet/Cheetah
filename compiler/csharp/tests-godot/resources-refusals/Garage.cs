using Godot;
using PurrNet.Cheetah;

// A Resource class that extends another of the game's
public partial class Garage : SimulatedIdentity
{
    [Export] public Wheel Front;
    public int Size;

    [Simulate] void Step() { Size = Front.Size; }
}
