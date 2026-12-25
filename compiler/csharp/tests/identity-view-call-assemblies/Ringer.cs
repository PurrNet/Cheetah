// A [ViewCall] of another assembly's class (Kit~, which uses.txt names), called from this one's simulated code: the
// event sent is this assembly's own, and its number is the method's, the one Kit's generated part plays it by.
using PurrNet.Cheetah;

public partial class Ringer : SimulatedIdentity
{
    public Kit.Bell bell;
    public int pulls;

    [Simulate]
    void Pull()
    {
        pulls++;
        if (pulls == 5) Kit.Tower.Toll(pulls, "the ringer");            // a static one: no object
        if (bell == null) return;
        if (pulls == 2) bell.Chime(0.5f);                               // on the bell, the defaults Kit declares
        if (pulls == 3) bell.Chime(1f, by: "the ringer");
        if (pulls == 4) bell.Crack();                                   // [ViewCall, Verified] there: waits here too
    }
}
