using PurrNet.Cheetah;
using UnityEngine;

// Once: a quarter turn about the world's y, then one more written as a turn after its rotation
public class Spinner : SimulatedIdentity
{
    public int wait = 2;                // Ticks until it acts: its parent is given in the first
    public bool done;

    [Simulate]
    void Spin()
    {
        if (wait > 0)
        {
            wait -= 1;
            return;
        }
        if (done) return;
        done = true;
        transform.Rotate(0, 90, 0, Space.World);
        transform.rotation *= Quaternion.Euler(0, 90, 0);
    }
}
