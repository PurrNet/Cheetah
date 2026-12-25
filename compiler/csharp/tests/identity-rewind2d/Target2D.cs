using PurrNet.Cheetah;

public class Target2D : SimulatedIdentity
{
    public int hits;

    [Simulate]
    void KeepRewind(PurrRigidbody2D rb)
    {
        if (!rb.rewind) rb.rewind = true;
    }
}
