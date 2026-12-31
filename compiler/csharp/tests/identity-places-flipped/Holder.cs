using PurrNet.Cheetah;

// What holds the others, itself under another or none: it goes there in its first tick, its own values kept
public class Holder : SimulatedIdentity
{
    public Holder under;
    public bool joined;

    [Simulate]
    void Join()
    {
        if (joined || under == null) return; // expect: PCS0902
        joined = true;
        transform.SetParent(under.transform, false);
    }
}
