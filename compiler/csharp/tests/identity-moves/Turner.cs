// A kinematic Rigidbody sent and turned in one tick, by two calls (a MovePosition and a MoveRotation, which are one
// target) on its thirtieth tick, a meter along z and a quarter turn about y, and by Move, which says both, on its
// fortieth, in a method of its own: back where it was, and turned back.

using PurrNet.Cheetah;
using UnityEngine;

public class Turner : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Turn()
    {
        ticks += 1;
        var rb = GetComponent<PurrRigidbody>();
        if (ticks == 30)
        {
            rb.MovePosition(rb.position + Vector3.forward);
            rb.MoveRotation(Quaternion.Euler(0, 90, 0));
        }
        if (ticks == 40)
            Turned();
    }

    void Turned()
    {
        GetComponent<PurrRigidbody>().Move(new Vector3(5, 2, 5), Quaternion.identity);
    }
}
