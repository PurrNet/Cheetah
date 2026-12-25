using PurrNet.Cheetah;
using UnityEngine;

// A method kept on one thread by something else it does: it changes another drifter. Nothing puts a drifter under a
// parent, so its `position` is its own place and costs nothing: the method is told what does keep it (PCS0906), and
// not that its `position` did.
public class Drifter : SimulatedIdentity
{
    public Drifter next;
    public int pushed;
    public Vector3 step;

    [Simulate]
    void Push()
    {
        next.pushed += 1; // expect: PCS0906 PCS0938
        transform.position += step;
    }
}
