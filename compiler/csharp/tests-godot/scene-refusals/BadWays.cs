using Godot;
using PurrNet.Cheetah;

// The match has a node from the line that hands it on, and Godot from its `AddChild`, so each way through the code adds it in that
// tick or frees it. Where a way does neither, it's said at the method that leaves it out
public partial class BadWays : SimulatedIdentity
{
    [Export] public PackedScene A;
    public BadWays Home, Kept;
    public PackedScene Gun;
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
}
