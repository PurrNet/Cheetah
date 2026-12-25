using PurrNet.Cheetah;

public class Target : SimulatedIdentity
{
    public int hits;

    [Simulate]
    void KeepRewind(PurrRigidbody rb)
    {
        if (!rb.rewind) rb.rewind = true;
    }
}
