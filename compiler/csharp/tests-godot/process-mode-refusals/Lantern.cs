using Godot;
using PurrNet.Cheetah;

public partial class Lantern : SimulatedIdentity
{
    [Export] public Lantern Other;
    [Export] public Wick Part;
    public int Mode;

    [Simulate]
    void Burn()
    {
        Other.ProcessMode = ProcessModeEnum.WhenPaused; // expect: PGC0014
        Other.ProcessMode |= ProcessModeEnum.Disabled; // expect: PGC0014
        Other.ProcessMode = ProcessMode = ProcessModeEnum.Disabled; // expect: PGC0014
        SetDeferred("process_mode", 4); // expect: PGC0014
        Part.ProcessMode = ProcessModeEnum.Disabled; // expect: PGC0014
    }
}
