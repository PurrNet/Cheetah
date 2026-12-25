using PurrNet.Cheetah;

public class Prep : SimulatedIdentity
{
    public int prepared;
    public int buffed;

    [Simulate, Before(Stages.Tick)]
    void Prepare() => prepared += 1;

    [Simulate, Before<Player>]
    void Buff() => buffed += 1;
}
