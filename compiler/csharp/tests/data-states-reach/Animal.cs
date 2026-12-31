using PurrNet.Cheetah;

// What the cat and the shepherd both have: another component of their entities than their own class's
public abstract class Animal : SimulatedIdentity
{
    public int fear;

    public virtual void Scare(int by) => fear += by;
}
