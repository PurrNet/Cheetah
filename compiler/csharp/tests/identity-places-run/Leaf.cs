using PurrNet.Cheetah;
using UnityEngine;

// Goes under the probe that is under the anchor, keeping its place in the world, and says what is above it
public class Leaf : SimulatedIdentity
{
    public Probe above;
    public Anchor top;
    public int wait = 2;                // Ticks until it acts: the probe is under the anchor after the first
    public bool held, same, rooted, under, itself, over, grand, last;
    public Vector3 place, parentPlace, rootPlace;

    [Simulate]
    void Climb()
    {
        if (wait > 0)
        {
            wait -= 1;
            return;
        }
        if (transform.parent == null) transform.SetParent(above.transform); // expect: PCS0938
    }

    [Simulate]
    void Look()
    {
        held = transform.parent != null;
        same = transform.parent == above.transform;
        rooted = transform.root == top.transform;
        under = transform.IsChildOf(top.transform);
        itself = transform.IsChildOf(transform);
        over = above.transform.IsChildOf(transform);
        grand = held && transform.parent.parent == top.transform;
        last = transform.root.parent == null;
        place = transform.position;
        parentPlace = transform.parent.position;
        rootPlace = transform.root.position;
    }
}
