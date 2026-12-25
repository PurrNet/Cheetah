using PurrNet.Cheetah;

public struct Knock : IEvent { public int times; }

// A second tree: a [Simulate] and an [On<T>] for an event sent to the entity, both of which a class under overrides:
// each entity runs its own class's, as a system or a handler with filters, never a test per entity.
public class Crate : SimulatedIdentity
{
    public int opened;
    public int knocks;

    [Simulate]
    protected virtual void Update() => opened++;

    [On<Knock>]
    protected virtual void Knocked(Knock knock) => knocks += knock.times;
}
