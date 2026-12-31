using Godot;

public partial class ItemData : Resource
{
    [Export] public int Price = 3;
    [Export] public int[] Steps = { 1, 2 };
    [Export] public Godot.Collections.Array<int> Odds;
    [Export] public Godot.Collections.Dictionary Tags;
    public int Seen;
}

public abstract partial class Part<T> : Resource { [Export] public T Weight; }

public partial class Wheel : Part<int> // expect: PCS0565
{
    [Export] public int Size;
}

public abstract partial class Paint : Resource { } // expect: PCS0565
