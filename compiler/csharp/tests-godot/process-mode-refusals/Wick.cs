using Godot;
using PurrNet.Cheetah;

public partial class Wick : SimulatedComponent
{
    public bool On;

    [Simulate]
    void Glow() => On = CanProcess(); // expect: PGC0014
}
