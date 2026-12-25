// The trigger over the crate's right side, asking what is in it on its tenth tick: the crate, whose collider it finds
// where the crate's left side is, out of the trigger, once; not the floor, which it is above, though it touches the
// Default layer, the crate's.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Pool : SimulatedIdentity
{
    public int ticks, held;
    public bool holdsCrate, touchesCrate, touchesFloor, onDefault;

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 10)
            return;
        var own = GetComponent<Collider2D>();
        var crate = Physics2D.OverlapPoint(new Vector2(-0.3f, 0.5f));
        var floor = Physics2D.OverlapPoint(new Vector2(3, -0.5f));
        var inside = new List<Collider2D>();
        held = own.GetContacts(inside);
        holdsCrate = held == 1 && inside[0] == crate;
        touchesCrate = own.IsTouching(crate);
        touchesFloor = own.IsTouching(floor);
        onDefault = own.IsTouchingLayers(1);
    }
}
