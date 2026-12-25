using PurrNet.Cheetah;
using UnityEngine;

// Once: another entity's rotation set in the world, and a step along the forward that gives it
public class Turner : SimulatedIdentity
{
    public Probe target;
    public int wait = 2;                // Ticks until it acts: its parent is given in the first
    public bool done;

    [Simulate]
    void Turn()
    {
        if (wait > 0)
        {
            wait -= 1;
            return;
        }
        if (done) return;
        done = true;
        target.transform.rotation = Quaternion.identity; // expect: PCS0903 PCS0938
        target.transform.Translate(0, 0, 1);
    }
}
