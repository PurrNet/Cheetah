using PurrNet.Cheetah;

public struct MixedDelivery : IEvent { }

public class ConflictingSends : SimulatedIdentity
{
    public int count;

    [Simulate]
    void Publish()
    {
        Match.Send(new MixedDelivery());
        this.Send(new MixedDelivery());
    }

    [On<MixedDelivery>]
    void Receive() => count++; // expect: PCS0531
}
