using PurrNet.Cheetah;

// A base whose Tick loops over FindAll: as `base.Tick()` its loop would be one entity's call
public class Counter : SimulatedIdentity
{
    public int total;

    [Simulate]
    protected virtual void Tick()
    {
        foreach (var unit in FindAll<Unit>())
            total += unit.health;
    }
}
