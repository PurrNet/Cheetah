using PurrNet.Cheetah;
using UnityEngine;

// Takes rounds out from under the holder and puts them back, by each line that changes a parent
public class Rack : SimulatedIdentity
{
    public Transform holder; // Saved off, with every round under it
    public Round a, b, c, d;
    public int ticks;

    [Simulate] public void OnTick()
    {
        ticks++;
        if (ticks == 2) a.transform.SetParent(null); // expect: PCS0938
        if (ticks == 4) a.transform.SetParent(holder);
        if (ticks == 6) a.transform.parent = null;
        if (ticks == 7) b?.transform.SetParent(transform);
        if (ticks == 8) Release(c);
        if (ticks == 9) c.transform.parent = holder; // expect: PCS0938
        if (ticks == 10) holder.DetachChildren(); // expect: PCS0938
    }

    void Release(Round round) => round.transform.SetParent(null); // expect: PCS0938
}
