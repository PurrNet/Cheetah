using PurrNet.Cheetah;
using UnityEngine;

// Once: a quarter turn about a point, which moves the place and turns the rotation
public class Orbiter : SimulatedIdentity
{
    public int wait = 2;                // Ticks until it acts: its parent is given in the first
    public bool done;

    [Simulate]
    void Orbit()
    {
        if (wait > 0)
        {
            wait -= 1;
            return;
        }
        if (done) return;
        done = true;
        transform.RotateAround(new Vector3(10, 0, 0), Vector3.up, 90);
    }
}
