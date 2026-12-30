using PurrNet.Cheetah;

public abstract class Beast : SimulatedIdentity, IHeavy
{
    public int size = 2;
    public int eaten;

    public virtual int Weight => size;
    public virtual float Height => 1;
    public abstract int Legs { get; }
    public int Paws => size * 2;

    // Its own: which class's, each class's copy of the method knows
    [Simulate]
    void Eat() => eaten += Weight + this.Legs;
}
