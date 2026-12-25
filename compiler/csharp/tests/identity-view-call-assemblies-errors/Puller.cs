// What a call of another assembly's [ViewCall] is refused for (Kit~ of identity-view-call-assemblies): an enum that
// assembly declares, which this one's code can't name in what it sends.
using PurrNet.Cheetah;

public partial class Puller : SimulatedIdentity
{
    public Kit.Bell bell;
    public int pulls;

    [Simulate]
    void Pull()
    {
        pulls++;
        if (pulls == 2) bell.Ring(0.5f); // expect: PCS0554
        if (pulls == 3) bell.Ring(1f, Kit.Peal.Soft); // expect: PCS0554
    }
}
