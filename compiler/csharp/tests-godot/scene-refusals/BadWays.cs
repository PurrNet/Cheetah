using System.Collections.Generic;
using Godot;
using PurrNet.Cheetah;

// The match has a node from the line that hands it on, and Godot from its `AddChild`, so each way through the code adds it in that
// tick or frees it. Where a way does neither, it's said at the method that leaves it out
public partial class BadWays : SimulatedIdentity
{
    [Export] public PackedScene A;
    public BadWays Home, Kept;
    public PackedScene Gun;
    public List<BadWays> All = new();
    public int Seen;

    [Simulate]
    void Hands()
    {
        Some(A.Instantiate<BadWays>());
        Early(A.Instantiate<BadWays>());
        Passed(A.Instantiate<BadWays>());
        Maybe(A.Instantiate<BadWays>());
        Never(A.Instantiate<BadWays>()); // expect: PGC0003 PCS0902
        var made = Given(); // expect: PGC0003
        if (Seen > 3) AddChild(made);
    }

    void Some(BadWays node) // expect: PGC0003
    {
        if (Seen > 0) AddChild(node);
    }

    void Early(BadWays node) // expect: PGC0003
    {
        if (Seen > 0) return;
        AddChild(node);
    }

    void Passed(BadWays node) => Last(node);

    void Last(BadWays node) // expect: PGC0003
    {
        switch (Seen)
        {
            case 0: AddChild(node); break;
            case 1: node.QueueFree(); break;
        }
    }

    void Maybe(BadWays node)
    {
        Home?.AddChild(node); // expect: PGC0003
    }

    void Never(BadWays node) => Seen++;

    BadWays Given()
    {
        var made = A.Instantiate<BadWays>();
        return made;
    }

    [Simulate]
    void Keeps()
    {
        Kept = A.Instantiate<BadWays>(); // expect: PGC0003
        if (Seen > 0) AddChild(Kept);
    }

    [Simulate]
    void Asks()
    {
        var made = A.Instantiate<BadWays>();
        Home?.AddChild(made); // expect: PGC0003
        AddChild(Home?.Gun.Instantiate<BadWays>()); // expect: PGC0003
    }

    // A way that needs the node and never adds it
    [Simulate]
    void Uses()
    {
        var kept = A.Instantiate<BadWays>();
        if (Seen > 3) Kept = kept; // expect: PGC0003
        else AddChild(kept);
        var grown = A.Instantiate<BadWays>(); // expect: PGC0003
        grown.Grow(); // expect: PCS0906
        var joined = A.Instantiate<BadWays>();
        if (Seen > 0 && Join(joined)) Seen++; // expect: PGC0003
        var free = A.Instantiate<BadWays>();
        for (int i = 0; i < 3; i++) // expect: PGC0003
            if (i == Seen)
            {
                AddChild(free);
                break;
            }
    }

    void Grow() => Seen++;

    bool Join(BadWays node)
    {
        AddChild(node);
        return true;
    }

    [Simulate]
    void Lists()
    {
        All.Add(A.Instantiate<BadWays>()); // expect: PGC0003
        foreach (var one in All)
            if (one.Seen > 0) AddChild(one); // expect: PCS0902
    }

    // One node is added once
    [Simulate]
    void Twice()
    {
        var made = A.Instantiate<BadWays>();
        AddChild(made);
        Home.AddChild(made); // expect: PGC0003
        Kept = A.Instantiate<BadWays>();
        AddChild(Kept);
        AddSibling(Kept); // expect: PGC0003
        var there = A.Instantiate<BadWays>();
        if (Seen > 0) Home.AddChild(there);
        AddChild(there); // expect: PGC0003
        AddSibling(there); // expect: PGC0003
        var one = A.Instantiate<BadWays>();
        if (Seen > 0) Home.AddChild(one);
        if (Seen <= 0) AddChild(one); // expect: PGC0003
        var handed = A.Instantiate<BadWays>();
        if (Seen > 0) Home.AddChild(handed);
        Join(handed); // expect: PGC0003
    }

    // A node beside one at the top of a scene has no parent in the match, added or not
    [Simulate]
    void Parents()
    {
        var asked = A.Instantiate<BadWays>();
        if (Seen > 2) GetParent().AddChild(asked);
        if (asked.GetParent() == null) asked.QueueFree(); // expect: PGC0003
    }

    // Nodes of this machine's tree, and its frames
    [Simulate]
    void Elsewhere()
    {
        var root = A.Instantiate<BadWays>();
        GetTree().Root.AddChild(root); // expect: PCS0548
        var current = A.Instantiate<BadWays>();
        GetTree().CurrentScene.AddChild(current); // expect: PGC0009
        Owner.AddChild(A.Instantiate<BadWays>()); // expect: PGC0009
        var late = A.Instantiate<BadWays>();
        Home.CallDeferred("add_child", late); // expect: PGC0009
    }
}
