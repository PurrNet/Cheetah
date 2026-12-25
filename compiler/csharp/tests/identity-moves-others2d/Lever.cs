// Another object's 2D body, sent to a place, from code that isn't its own, through a PurrRigidbody2D it keeps and one a
// query finds: the lift rises 5 cm a tick from its tenth tick to its nineteenth; the box at (0, 5) is turned a quarter
// on its thirtieth, and sent to (1, 6), turned back, on its fortieth.

using PurrNet.Cheetah;
using UnityEngine;

public class Lever : SimulatedIdentity
{
    public int ticks;
    public Slab slab;
    private PurrRigidbody2D lift;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (lift == null && slab != null)
            lift = slab.GetComponent<PurrRigidbody2D>();
        if (ticks >= 10 && ticks < 20 && lift != null)
            lift.MovePosition(lift.position + Vector2.up * 0.05f);
    }

    [Simulate]
    void Turn()
    {
        if (ticks != 30 && ticks != 40)
            return;
        var found = Physics2D.OverlapPoint(new Vector2(0, 5));
        if (found == null)
            return;
        var box = found.GetComponentInParent<PurrRigidbody2D>();
        if (box == null)
            return;
        if (ticks == 30)
            box.MoveRotation(90);
        else
            box.MovePositionAndRotation(new Vector2(1, 6), 0);
    }
}
