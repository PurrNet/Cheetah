using PurrNet.Cheetah;

public struct Knock : IEvent { public int times; }

// A second tree: a [Simulate] and an [On<T>] for an event sent to the entity, both of which a class under overrides:
// each entity runs its own class's, as a system or a handler with filters, never a test per entity.
public partial class Crate : SimulatedIdentity
{
    public int opened;
    public int knocks;

    [Simulate]
    protected virtual void Update() => opened++;

    // Calls of a method with no body, which C# leaves out: here, and in a class with none above or under it (Knocker)
    partial void Rattled(int times);

    [On<Knock>]
    protected virtual void Knocked(Knock knock)
    {
        knocks += knock.times;
        Rattled(knocks);
    }
}
