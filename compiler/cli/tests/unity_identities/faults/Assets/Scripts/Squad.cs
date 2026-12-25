using PurrNet.Cheetah;

public class Squad : SimulatedIdentity
{
    public int size;

    // What needs a Sidekick beside each Squad, which no object can have
    [Simulate]
    void Count(Game.Sidekick sidekick)
    {
        size += 1;
    }

    // ...and an Inner, which none can have either
    [Simulate]
    void CountInner(Game.Enemy.Inner inner)
    {
        size += 2;
    }
}
