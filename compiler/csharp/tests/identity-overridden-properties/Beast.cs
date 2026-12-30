using PurrNet.Cheetah;

public abstract class Beast : SimulatedIdentity, IHeavy
{
    public int size = 2;
    public int eaten;

    public virtual int Weight => size;
    public virtual float Height => 1;
    public abstract int Legs { get; }
    public int Paws => size * 2;

    // What these read and call is the entity's own class's, so each class has its own of them, as it has of a method
    public int Worth => Weight * 10 + (this).Walk();
    public virtual int Rank => Worth + 1;
    protected virtual int Walk() => Legs;
    public int Twice() => Worth * 2;

    // A value kept with the component, which some classes keep another of, and some work out
    public virtual int MaxHp { get; } = 100;
    public int Half => MaxHp / 2;

    public virtual int Reach => transform.childCount * 10 + size;
    public int Nest => transform.childCount * 10 + size + 1; // The same of every class
    public float Edge => transform.localPosition.y + size;

    // Its own: which class's, each class's copy of the method knows
    [Simulate]
    void Eat() => eaten += Weight + this.Legs;

    public int worth;

    [Simulate]
    void Rate() => worth = Worth + Rank * 1000;
}
