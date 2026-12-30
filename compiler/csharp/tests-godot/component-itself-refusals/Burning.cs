using Godot;
using PurrNet.Cheetah;

// What a SimulatedComponent hasn't in the match: nodes under it, a place of its own in the tree, and a class that isn't said
public partial class Burning : SimulatedComponent
{
    public int Under;

    [Simulate]
    void Burn()
    {
        Under = GetChildCount(); // expect: PGC0003
        Under += GetParent().GetChildCount();
        if (GetChild(0) != null) // expect: PGC0003
            Under++;
        Reparent(GetParent().GetParent()); // expect: PGC0007
    }
}
