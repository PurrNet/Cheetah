using PurrNet.Cheetah;
using UnityEngine;

// The same shape with a component added in place of the object turned off: what the schedule says of the two is
// the same (threads.expected).
public class Sleeper : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Update()
    {
        ticks += 1;
        if (ticks == 3)
            AddComponent<Asleep>();
    }
}
