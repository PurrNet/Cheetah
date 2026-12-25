using PurrNet.Cheetah;

public class Burning : SimulatedIdentity
{
    public int heat;
    public int setUp;  // 1 once its Setup has run
    public int burned; // The ticks it has been there for, from the one after it is added
    public int lit;    // What a Lit sent after the add found: its `by` and this heat

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned spawned) => setUp = 1;

    [On<Lit>]
    void Light(Lit sent) => lit = sent.by + heat;

    [Simulate]
    void Burn() => burned += 1;
}
