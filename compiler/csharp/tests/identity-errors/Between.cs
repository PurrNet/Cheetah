using PurrNet.Cheetah;

public class Between : SimulatedIdentity
{
    public int turns;

    [Simulate, Before(Stages.Tick), After(Stages.Tick)]
    void Both() => turns += 1; // expect: PCS1136
}
