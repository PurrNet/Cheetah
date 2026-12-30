using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Takes a crate, puts it beside another by that one's own parent, and gives it back to where it was
public class Hand : SimulatedIdentity
{
    public Crate a, b, c, filed;
    public GameObject loose; // A crate and a drifter, made by the match
    public int ticks, tops;
    public Queue<Crate> line = new Queue<Crate>();

    [Simulate] public void OnTick()
    {
        ticks++;
        if (ticks == 1) Instantiate(loose);
        if (ticks == 1)
        {
            line.Enqueue(a);
            line.Enqueue(b);
            line.Enqueue(c);
        }
        // (A and B are, each taken from the line once; C isn't)
        if (line.Count > 0 && line.Dequeue().transform.parent == null) tops++; // expect: PCS0938
        if (ticks == 2) b.transform.SetParent(a.transform); // expect: PCS0938
        if (ticks == 4) b.transform.SetParent(c.transform.parent); // expect: PCS0938
        if (ticks == 6) b.transform.SetParent(a.transform.parent);
        if (ticks == 6) filed.transform.SetParent(a.transform); // expect: PCS0938
        if (ticks == 8) filed.transform.SetParent(null);
        if (ticks == 8) c.transform.parent.gameObject.GetComponent<Crate>().n = 30; // expect: PCS0938
    }
}
