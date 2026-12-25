// A kinematic body whose box sits on Offset (0, 0.5), a meter wide: at its tenth tick the box goes up to Offset
// (0, 2.5), kept in a field as its own collider. A point overlap where the box was and where it goes says which it's in.

using PurrNet.Cheetah;
using UnityEngine;

public class Lifter : SimulatedIdentity
{
    public int ticks;
    public Vector2 before, after;
    public bool foundLow, foundHigh;
    Collider2D box;

    void Awake()
    {
        box = GetComponent<Collider2D>();
    }

    [Simulate]
    void Lift()
    {
        ticks += 1;
        foundLow = Physics2D.OverlapPoint(new Vector2(40, 0.5f)) != null;
        foundHigh = Physics2D.OverlapPoint(new Vector2(40, 2.5f)) != null;
        if (ticks == 10)
        {
            before = box.offset;
            box.offset = new Vector2(0, 2.5f);
            after = box.offset;
        }
    }
}
