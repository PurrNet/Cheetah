using Godot;

public partial class ItemData : Resource
{
    [Export] public int Price = 3;
    [Export] public int[] Steps = { 1, 2 };
    [Export] public Godot.Collections.Array<int> Odds;
    [Export] public Godot.Collections.Dictionary Tags;
    public int Seen;
}

public abstract partial class Part : Resource { [Export] public int Weight; }

public partial class Wheel : Part // expect: PCS0565
{
    [Export] public int Size;
}
