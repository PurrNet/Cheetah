using Godot;
using PurrNet.Cheetah;

namespace Game;

// What a class overrides is handed what the call has: a node it changes, the match's rolls, a ref
public abstract partial class Effect : Resource
{
    public abstract int Cost { get; }
    [Export] public virtual int Uses { get; set; } = 1;

    public virtual void Land(Target target, int times) { }
    public abstract void Count(ref int total);
}

public partial class Burn : Effect
{
    [Export] public override int Cost { get; } = 4;
    [Export] public float Heat = 2f;

    public override void Land(Target target, int times)
    {
        base.Land(target, times);
        target.Hot += Heat * times;
    }

    public override void Count(ref int total) => total += 1;
}

public partial class Push : Effect
{
    public override int Cost => Uses * 2;
    [Export] public override int Uses { get; set; } = 5;

    public override void Land(Target target, int times)
    {
        if (times == 0) return;
        target.Hot = Random.Range(0f, 1f);
    }

    public override void Count(ref int total) { total += 2; }
}
