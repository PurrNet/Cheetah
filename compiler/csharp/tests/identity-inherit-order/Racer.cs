// An order names a method and what runs in its place for the classes under it: `[After(nameof(Turn))]` waits for a
// Champion's Turn too, whichever of the two an entity has, and an override runs where the method it replaces would.

using PurrNet.Cheetah;

public struct Hit : IEvent
{
    public int amount;
}

public class Racer : SimulatedIdentity
{
    public int steps, turns;

    [Simulate, After(nameof(Turn))] protected virtual void Shoot() { steps = turns; }
    [Simulate] protected virtual void Turn() { turns++; }
    [Simulate, After(nameof(Shoot))] protected virtual void Aim() { steps++; }

    // Written once for each class whose Bonus it calls
    [Simulate] void Lap() { Bonus(); }
    [Simulate, After(nameof(Lap))] void Count()
    {
        steps++;
        if (steps == 30)
            this.Send(new Hit { amount = 1 });
    }
    protected virtual void Bonus() { turns += 2; }

    [On<Hit>, After(nameof(Hurt))] void Limp(Hit e) { steps -= e.amount; }
    [On<Hit>] protected virtual void Hurt(Hit e) { turns -= e.amount; }
}
