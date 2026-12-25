using PurrNet.Cheetah;

// A read through `Instance` behind the test a Unity script writes first (ViaInstance.cs says what this is timed for)
public class ViaGuard : SimulatedIdentity
{
    public int seen;

    [Simulate]
    void Read()
    {
        if (Manager.Instance == null) return;
        seen += Manager.Instance.score;
    }
}
