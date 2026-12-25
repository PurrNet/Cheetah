using PurrNet.Cheetah;
using UnityEngine;

// Turns the Lamp's object off in its third tick and on in its sixth
public class Switcher : SimulatedIdentity
{
    public Lamp lamp;
    public int ticks;

    [Simulate]
    void Flip()
    {
        ticks++;
        if (ticks == 3) lamp.gameObject.SetActive(false); // expect: PCS0938
        if (ticks == 6) lamp.gameObject.SetActive(true);
    }
}
