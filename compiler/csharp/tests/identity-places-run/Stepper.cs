using PurrNet.Cheetah;
using UnityEngine;

// Once: a step along its own forward as it is in the world, then one along the world's
public class Stepper : SimulatedIdentity
{
    public int wait = 2;                // Ticks until it acts: its parent is given in the first
    public bool done;

    [Simulate]
    void Step()
    {
        if (wait > 0)
        {
            wait -= 1;
            return;
        }
        if (done) return;
        done = true;
        transform.Translate(0, 0, 1);
        transform.Translate(0, 3, 0, Space.World);
    }
}
