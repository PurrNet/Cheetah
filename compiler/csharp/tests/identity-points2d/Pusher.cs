// A Rigidbody2D pushed at a point with AddForceAtPosition, on its third tick, once the step has its body: as Unity's
// 2D pushes one (measured), it goes as a push at its center would take it, and turns by
// the push's turn about its center of mass over its inertia.
//
// - kind 0: (0, 10) at once, half a meter along x from its middle: 10 m/s up, turning 5 / (1/6) = 30 rad/s;
// - kind 1: the same as a force (Unity's default mode), over the tick: a fiftieth of it, 0.2 m/s and 0.6 rad/s;
// - kind 2: (0, 5) at once at its place, a meter short of its middle along x: 5 m/s up, turning -30 rad/s (under
//   Box2D's cap on a spin, an eighth of a turn a step: 39.27 rad/s at 50 ticks a second).

using PurrNet.Cheetah;
using UnityEngine;

public class Pusher : SimulatedIdentity
{
    public int kind;
    public int ticks;

    [Simulate]
    void Push()
    {
        ticks += 1;
        if (ticks != 3)
            return;
        var rb = GetComponent<PurrRigidbody2D>();
        if (kind == 0)
            rb.AddForceAtPosition(new Vector2(0, 10), rb.position + new Vector2(0.5f, 0), ForceMode2D.Impulse);
        else if (kind == 1)
            rb.AddForceAtPosition(new Vector2(0, 10), rb.position + new Vector2(0.5f, 0));
        else
            rb.AddForceAtPosition(new Vector2(0, 5), rb.position, ForceMode2D.Impulse);
    }
}
