using PurrNet.Cheetah;

// A reference to the class's own kind may name the entity the method runs for, so a change of this entity's own
// fields between two reads through the reference keeps them apart: the second is read again.
public class Link : SimulatedIdentity
{
    public Link next;
    public int turns;
    public int seen;
    public int pushes;
    public int pushed;
    public int both;

    [Simulate]
    void Turn()
    {
        if (next == null) return; // expect: PCS0902
        int was = next.turns; // expect: PCS0902
        turns += 1;
        seen = was + next.turns; // expect: PCS0902
    }

    // And a change through it, which may be of this entity: both changes are kept
    [Simulate]
    void Push()
    {
        if (next == null) return; // expect: PCS0902
        pushes += 1;
        both += 1;
        next.pushed += 1; // expect: PCS0906
        next.both += 1;
    }
}
