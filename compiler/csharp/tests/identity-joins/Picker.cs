using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Reads of a reference are one read for a run of statements where nothing between them can change what they read.
// What this step lowers its own way is something between them too.
public class Picker : SimulatedIdentity
{
    public List<Mark> marked = new List<Mark>();
    public Mark low, high, target;
    public Picker next;
    public int cursor, first, second, third, both, kept, above, sure, after, turns, own, since;
    public int? best, slot;
    public Quaternion rotation = Quaternion.identity, facing = Quaternion.identity;
    public Vector3 angles;
    public float turn;

    public int Index
    {
        get => cursor;
        set => cursor = value;
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        marked.Add(low);
        marked.Add(high);
    }

    // A property's `set` is its code, which changes what says which entity is read: the read after it is another
    [Simulate]
    void Picks()
    {
        if (marked.Count < 2) return;
        cursor = 0;
        first = marked[cursor].worth; // expect: PCS0938
        Index = cursor + 1;
        second = marked[cursor].worth;
    }

    // Two `?.` of one reference in a statement, a value kept from each, and two compared: each read stays behind
    // the test that guards it
    [Simulate]
    void Guards()
    {
        both = (target?.worth ?? 1) + (target?.rank ?? 2);
        int? worth = target?.worth;
        int? rank = target?.rank;
        kept = (worth ?? 3) + (rank ?? 4);
        above = target?.worth > 5 && target?.rank > 1 ? 1 : 0;
    }

    // `??=` changes the reference: what is read after it is read again. (The read before it is of no entity in the
    // first tick, where C# would throw and the simulation reads a `Mark` of zeros)
    [Simulate]
    void Fills()
    {
        third = target.worth; // expect: PCS0938
        target ??= high;
        sure = target.worth;
    }

    // A read that is sure to run, then the same behind `?.`: one read, in front of the first
    [Simulate]
    void Sure()
    {
        first += low.worth; // expect: PCS0938
        second += low?.rank ?? 0;
        third += low?.worth ?? 0;
    }

    // A rotation's angles set, and `??=` of a value, through a reference to another picker: assignments as any other
    // is. What is read through the reference after each is read again, the two reads with nothing between them are
    // one, and what another kind holds (`low`) is read once. (Each read is kept in a local, so that nothing else
    // stands between two of them)
    [Simulate]
    void Turns()
    {
        if (next == null) return; // expect: PCS0902
        turns += 1;
        turn += 10f * low.rank; // expect: PCS0938
        Vector3 before = next.rotation.eulerAngles; // expect: PCS0902
        next.rotation.eulerAngles = new Vector3(0f, turn, 0f); // expect: PCS0906
        Vector3 now = next.rotation.eulerAngles; // expect: PCS0902
        int had = next.best ?? 0; // expect: PCS0902
        next.best ??= low.rank + 6; // expect: PCS0906
        int has = next.best ?? 0; // expect: PCS0902
        angles = before + now;
        after = had + has;
        cursor = low.rank;
    }

    // A change through the reference in front of two reads of it, and none after them: the local the two reads are
    // kept in has the reference's own name, as the change's block has
    [Simulate]
    void Since()
    {
        if (next == null) return; // expect: PCS0902
        next.sure = 5; // expect: PCS0906
        int sure = next.sure; // expect: PCS0902
        int rank = next.cursor; // expect: PCS0902
        since = sure * 10 + rank;
    }

    // The same of the code's own: what says which mark is read is the value the `??=` gives, and the rotation the
    // angles make (half a turn about y, whose `y` is 1)
    [Simulate]
    void Own()
    {
        if (marked.Count < 2) return;
        int from = marked[slot ?? 0].worth; // expect: PCS0938
        slot ??= 1;
        int to = marked[slot ?? 0].worth;
        int flat = marked[facing.y > 0.5f ? 1 : 0].rank; // expect: PCS0938
        facing.eulerAngles = new Vector3(0f, 180f, 0f);
        int turned = marked[facing.y > 0.5f ? 1 : 0].rank;
        own = from * 1000 + to * 100 + flat * 10 + turned;
    }
}
