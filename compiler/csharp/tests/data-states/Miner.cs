using PurrNet.Cheetah;

// What the states share is in the base's own method, which each calls first (`base.Tick(miner)`) and then goes on with
// its fields: the base only counts, though the states that override it are replaced in theirs
public abstract class MinerState
{
    public int ticks;
    public virtual void Tick(Miner miner) => ticks++;
}

public class DigState : MinerState
{
    public override void Tick(Miner miner)
    {
        base.Tick(miner);
        miner.ore += ticks;
        if (ticks >= 3)
            miner.state = new HaulState();
    }
}

public class HaulState : MinerState
{
    public override void Tick(Miner miner)
    {
        base.Tick(miner);
        miner.hauled = ticks;
        if (ticks >= 5)
            miner.state = new DigState();
    }
}

public class Miner : SimulatedIdentity
{
    public int ore, hauled;
    public MinerState state = new DigState();

    [Simulate]
    void Tick() => state.Tick(this);
}
