using PurrNet.Cheetah;

// Goes under the anchor in its first tick, its own values kept (`worldPositionStays` false): its place in the world
// is then the anchor's times them. It is there when the tick ends.
public class Under : SimulatedIdentity
{
    public Anchor anchor;
    public bool joined;

    [Simulate]
    void Join()
    {
        if (joined) return;
        joined = true;
        transform.SetParent(anchor.transform, false); // expect: PCS0938
    }
}
