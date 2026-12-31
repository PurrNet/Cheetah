using Godot;
using PurrNet.Cheetah;

public partial class Snare : SimulatedArea2D
{
    [Export] public Snare Other;
    public bool On;

    [Simulate]
    void Step()
    {
        On = Other.Monitoring |= On; // expect: PCS0515
        Monitorable = false; // expect: PCS0510
    }

    [View]
    void Show(Snare snare)
    {
        snare.Monitoring = false; // expect: PCS0553
    }
}
