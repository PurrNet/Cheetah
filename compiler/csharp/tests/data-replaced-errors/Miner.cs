using PurrNet.Cheetah;

public class Miner : SimulatedIdentity
{
    public Shift shift = new Dig();

    [Simulate]
    void Tick() => shift.Tick(this);

    public virtual void Swap() { }
}

[System.Serializable]
public abstract class Shift
{
    public int swings;

    public abstract void Tick(Miner miner);
}

// Its miner swaps nothing, but the class under it does
public class Dig : Shift
{
    public override void Tick(Miner miner)
    {
        if (miner == null)
            return;
        miner.Swap();
        swings++; // expect: PCS0536
    }
}

public class Haul : Shift
{
    public override void Tick(Miner miner) => swings++;
}
