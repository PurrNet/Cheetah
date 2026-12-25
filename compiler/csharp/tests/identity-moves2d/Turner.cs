// A kinematic Rigidbody2D going along x at 1 m/s, sent and turned in one tick by two calls (a MovePosition and a
// MoveRotation in degrees, which are one target) on its thirtieth tick, a meter up and a quarter turn: there, and going
// along x again after it. On its fortieth it's sent back to where it started and turned back by
// MovePositionAndRotation, which says both, with a rotation, in a method of its own.

using PurrNet.Cheetah;
using UnityEngine;

public class Turner : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Turn()
    {
        ticks += 1;
        var rb = GetComponent<PurrRigidbody2D>();
        if (ticks == 30)
        {
            rb.MovePosition(rb.position + Vector2.up);
            rb.MoveRotation(90f);
        }
        if (ticks == 40)
            Turned();
    }

    void Turned()
    {
        GetComponent<PurrRigidbody2D>().MovePositionAndRotation(new Vector2(5, 2), Quaternion.identity);
    }
}
