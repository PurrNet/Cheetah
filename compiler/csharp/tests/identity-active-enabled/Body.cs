using PurrNet.Cheetah;
using UnityEngine;

// Another script of the same object, which goes on while the Glow is off. Its turn of the Glow beside it (never
// reached in the tests' ticks) writes nothing of the Glow's data: the Glow is asked for, not bound
public class Body : SimulatedIdentity
{
    public int ticks;

    [Simulate] public void OnTick()
    {
        ticks += 1;
        if (ticks == 1000) GetComponent<Glow>().enabled = true;
    }
}
