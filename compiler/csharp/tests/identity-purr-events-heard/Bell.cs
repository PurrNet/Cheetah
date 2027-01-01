using PurrNet.Cheetah;

public class Bell : SimulatedIdentity
{
    public int rung;

    [Simulate]
    void Tick()
    {
        rung++;
        Send(new Rang { times = rung });
    }
}
