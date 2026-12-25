using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// Takes orbs from the pool and gives them back, a tick at a time, and keeps what it was given, in a Stack and a
// HashSet of its own, to read back: tick 2 takes one, tick 3 gives it back, ticks 4, 5 and 6 take one each (the
// pool made two as it woke, so the third is made then), and tick 7 gives back the last taken.
public class User : SimulatedIdentity
{
    public int ticks, taken, different;
    public GameObject first, second, third, fourth, last;
    Stack<GameObject> held = new Stack<GameObject>();
    HashSet<GameObject> seen = new HashSet<GameObject>();

    [Simulate]
    void Tick()
    {
        ticks++;
        if (ticks == 2 || ticks == 4 || ticks == 5 || ticks == 6)
        {
            var orb = ObjectPool.Instance.Get("orb", new Vector3(ticks, 0, 0), Quaternion.identity); // expect: PCS0904 PCS0905 PCS0938
            held.Push(orb);
            seen.Add(orb);
            taken++;
            if (ticks == 2) first = orb;
            if (ticks == 4) second = orb;
            if (ticks == 5) third = orb;
            if (ticks == 6) fourth = orb;
        }
        if (ticks == 3 || ticks == 7)
        {
            var back = held.Pop(); // expect: PCS0918
            ObjectPool.Instance.Return(back); // expect: PCS0904 PCS0905
            last = back;
        }
        different = seen.Count;
    }
}
