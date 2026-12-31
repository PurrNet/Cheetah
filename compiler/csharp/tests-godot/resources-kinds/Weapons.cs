using Godot;

namespace Game;

// Resources that extend one another: one data type of the root's name, whose rows each say which class they are of
public abstract partial class Weapon : Resource
{
    [Export] public int Damage = 3;
    [Export] public Weapon Next { get; set; }

    public abstract int Hit(int level);
    public virtual float Reach() => 1f;
    public virtual string Label => "weapon";
    public int Twice(int level) => Hit(level) * 2;
}

public partial class Sword : Weapon
{
    [Export] public int Edge = 2;

    public override int Hit(int level) => Damage + Edge * level;
    public override string Label => "sword";
}

public partial class Greatsword : Sword
{
    [Export] public float Length = 2.5f;

    public override int Hit(int level) => base.Hit(level) + 10;
    public override float Reach() => base.Reach() + Length;
    public override string Label => "great " + base.Label;
}

public partial class Bow : Weapon
{
    [Export] public int Edge = 7; // (a column of its own)
    [Export] public PackedScene Arrow;

    public override int Hit(int level)
    {
        if (level > 3) return Edge;
        return Damage;
    }
}
