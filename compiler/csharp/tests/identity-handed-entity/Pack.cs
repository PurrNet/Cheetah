using PurrNet.Cheetah;

// Hands its own Bag: the entity handed beside it is its own
public class Pack : SimulatedIdentity
{
    [Simulate]
    void Tick() => Helper.Consume(GetComponent<Bag>(), 10);
}
