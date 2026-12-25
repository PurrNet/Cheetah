using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A method that starts a coroutine, overridden under its class (Glinter.cs), and called for another entity through
// a reference (Spotter.cs): which class's runs is picked as it is called, and a task started through that pick
// isn't built
public class Flasher : SimulatedIdentity
{
    public int health = 10;
    public int flashes;

    [Simulate]
    void Tick()
    {
        Hurt(0);
    }

    public virtual void Hurt(int by)
    {
        health -= by;
        StartCoroutine(Flash()); // expect: PCS0915
    }

    IEnumerator Flash()
    {
        flashes += 1;
        yield return new WaitForSeconds(0.1f);
        flashes -= 1;
    }
}
