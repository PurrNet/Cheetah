using PurrNet.Cheetah;

// Puts its entity under another, once: so that the place Lobby.Leave reads in the world's space is not its own
public class Hung : SimulatedIdentity
{
    public Lobby under;
    public bool done;

    [Simulate]
    void Hang()
    {
        if (done) return;
        transform.SetParent(under.transform, false); // expect: PCS0938
        done = true;
    }
}
