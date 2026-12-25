using PurrNet.Cheetah;
using UnityEngine.Events;

// A publisher whose UnityEvent the Inspector wires to a Panel, and a class under it (Dial.cs) with one of its own: an
// object of the class below has the Inspector's listeners of both classes' events switched off, since the match
// calls them (each part's `Purr__Quiet` hands up to the class above).
public partial class Gauge : SimulatedIdentity
{
    public int level;
    public UnityEvent onFull;

    [Simulate]
    void Rise()
    {
        level += 1;
        if (level == 3) onFull.Invoke(); // expect: PCS0920 PCS0936
    }
}
