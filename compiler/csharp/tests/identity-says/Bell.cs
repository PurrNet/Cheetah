using PurrNet.Cheetah;
using UnityEngine;

// Has a line that's only shown, and is studied before the class that reads `Safe.Said`: what shows it is written once
public partial class Bell : SimulatedIdentity
{
    public int rings;

    [Simulate]
    void Ring()
    {
        if (++rings == 2)
            View(() => Debug.Log("ding"));
    }
}
