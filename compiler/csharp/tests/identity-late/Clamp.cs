using PurrNet.Cheetah;
using UnityEngine;

// A clamp applied after the move, as Unity's LateUpdate is: declared before the Update it follows, which the
// simulation runs first all the same.
public class Clamp : SimulatedIdentity
{
    public float height;
    public int updateAt, lateAt;

    [Simulate]
    void LateUpdate(ref Stamps stamps)
    {
        if (height > 3) height = 3;
        stamps.next += 1;
        lateAt = stamps.next;
    }

    [Simulate]
    void Update(ref Stamps stamps)
    {
        height += 1;
        stamps.next += 1;
        updateAt = stamps.next;
    }
}
